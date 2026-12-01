// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/list_config.h"

#include <algorithm>

#include "base/files/file_util.h"
#include "base/hash/sha1.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "components/prefs/pref_service.h"
#include "haze/components/content_blocker/prefs.h"
#include "haze/third_party/filter_lists/catalog.h"
#include "url/gurl.h"

namespace haze::content_blocker {

namespace {

bool IsDisabled(const PrefService& local_state, const char* id) {
  const base::ListValue& disabled = local_state.GetList(prefs::kDisabledLists);
  return std::ranges::any_of(disabled, [id](const base::Value& value) {
    return value.is_string() && value.GetString() == id;
  });
}

// Only http(s) URLs are fetched; anything else in the pref is ignored.
std::vector<std::string> CustomListUrls(const PrefService& local_state) {
  std::vector<std::string> urls;
  for (const base::Value& value : local_state.GetList(prefs::kCustomListUrls)) {
    if (value.is_string() && GURL(value.GetString()).SchemeIsHTTPOrHTTPS()) {
      urls.push_back(value.GetString());
    }
  }
  return urls;
}

}  // namespace

ListConfig::ListConfig() = default;
ListConfig::ListConfig(ListConfig&&) = default;
ListConfig& ListConfig::operator=(ListConfig&&) = default;
ListConfig::~ListConfig() = default;

base::FilePath PathForDefaultList(const base::FilePath& dir,
                                  const std::string& id) {
  return dir.AppendASCII(id + ".txt");
}

// The URL is the user's; a hash keeps it out of the file name.
base::FilePath PathForCustomList(const base::FilePath& dir,
                                 const std::string& url) {
  std::string hash = base::HexEncode(base::SHA1Hash(base::as_byte_span(url)));
  return dir.AppendASCII("custom-" + hash.substr(0, 16) + ".txt");
}

ListConfig ReadListConfig(const PrefService& local_state,
                          const base::FilePath& dir) {
  ListConfig config;
  for (const filter_lists::DefaultList& list : filter_lists::kDefaultLists) {
    if (!IsDisabled(local_state, list.id)) {
      config.lists.push_back(
          {PathForDefaultList(dir, list.id), list.resource_id});
    }
  }
  for (const std::string& url : CustomListUrls(local_state)) {
    config.lists.push_back({PathForCustomList(dir, url), 0});
  }
  config.custom_rules = local_state.GetString(prefs::kCustomRules);
  return config;
}

std::vector<ListUpdater::Source> UpdateSources(const PrefService& local_state,
                                               const base::FilePath& dir) {
  std::vector<ListUpdater::Source> sources;
  for (const filter_lists::DefaultList& list : filter_lists::kDefaultLists) {
    if (!IsDisabled(local_state, list.id)) {
      sources.push_back({list.url, PathForDefaultList(dir, list.id)});
    }
  }
  for (const std::string& url : CustomListUrls(local_state)) {
    sources.push_back({url, PathForCustomList(dir, url)});
  }
  return sources;
}

std::vector<std::string> LoadLists(const ListConfig& config,
                                   const ResourceLoader& load_resource) {
  std::vector<std::string> lists;
  for (const ListConfig::List& list : config.lists) {
    std::string text;
    if (!base::ReadFileToString(list.path, &text) && list.resource_id) {
      text = load_resource.Run(list.resource_id);
    }
    if (!text.empty()) {
      lists.push_back(std::move(text));
    }
  }
  if (!config.custom_rules.empty()) {
    lists.push_back(config.custom_rules);
  }
  return lists;
}

}  // namespace haze::content_blocker
