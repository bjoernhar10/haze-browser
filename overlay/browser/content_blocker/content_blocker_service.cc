// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/content_blocker/content_blocker_service.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "chrome/browser/browser_process.h"
#include "chrome/common/chrome_paths.h"
#include "components/prefs/pref_service.h"
#include "haze/components/content_blocker/list_config.h"
#include "haze/components/content_blocker/list_updater.h"
#include "haze/components/content_blocker/prefs.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "ui/base/resource/resource_bundle.h"

namespace haze::content_blocker {

namespace {

base::FilePath ListsDir() {
  base::FilePath user_data;
  base::PathService::Get(chrome::DIR_USER_DATA, &user_data);
  return user_data.AppendASCII("Haze Filter Lists");
}

// ResourceBundle may be read from any thread.
std::string LoadBundledList(int resource_id) {
  return ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
      resource_id);
}

}  // namespace

// static
ContentBlockerService& ContentBlockerService::Get() {
  static base::NoDestructor<ContentBlockerService> service;
  return *service;
}

ContentBlockerService::ContentBlockerService() : lists_dir_(ListsDir()) {
  PrefService* local_state = g_browser_process->local_state();
  updater_ = std::make_unique<ListUpdater>(
      local_state, g_browser_process->shared_url_loader_factory(),
      base::BindRepeating(
          [](const base::FilePath& dir) {
            return UpdateSources(*g_browser_process->local_state(), dir);
          },
          lists_dir_),
      base::BindRepeating(&ContentBlockerService::Rebuild,
                          base::Unretained(this)));

  pref_registrar_.Init(local_state);
  auto rebuild = base::BindRepeating(&ContentBlockerService::Rebuild,
                                     base::Unretained(this));
  pref_registrar_.Add(prefs::kDisabledLists, rebuild);
  pref_registrar_.Add(prefs::kCustomRules, rebuild);
  pref_registrar_.Add(
      prefs::kCustomListUrls,
      base::BindRepeating(&ContentBlockerService::OnCustomListsChanged,
                          base::Unretained(this)));

  Rebuild();
  updater_->Start();
}

ContentBlockerService::~ContentBlockerService() = default;

void ContentBlockerService::Rebuild() {
  engine_.Update(base::BindOnce(
      [](ListConfig config) {
        return LoadLists(config, base::BindRepeating(&LoadBundledList));
      },
      ReadListConfig(*g_browser_process->local_state(), lists_dir_)));
}

// A new list has no copy yet: build without it now, fetch it, and build
// again once it is there (the updater calls Rebuild()).
void ContentBlockerService::OnCustomListsChanged() {
  Rebuild();
  updater_->FetchMissing();
}

void ContentBlockerService::SetListsForTesting(std::vector<std::string> lists) {
  pref_registrar_.RemoveAll();
  engine_.Update(base::BindOnce(
      [](std::vector<std::string> lists) { return lists; }, std::move(lists)));
}

}  // namespace haze::content_blocker
