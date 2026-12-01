// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_LIST_CONFIG_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_LIST_CONFIG_H_

#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "haze/components/content_blocker/list_updater.h"

class PrefService;

namespace haze::content_blocker {

// What the shared engine is built from, as the prefs say right now. Read on
// the UI thread, loaded on the engine's sequence.
struct ListConfig {
  struct List {
    // The downloaded copy; may not exist yet.
    base::FilePath path;
    // The bundled snapshot to fall back to, or 0 for a list the user added.
    int resource_id = 0;
  };

  ListConfig();
  ListConfig(ListConfig&&);
  ListConfig& operator=(ListConfig&&);
  ~ListConfig();

  std::vector<List> lists;
  std::string custom_rules;
};

// Where the copy of the list at `url` lives in `dir`; the same for the
// updater and the loader.
base::FilePath PathForDefaultList(const base::FilePath& dir,
                                  const std::string& id);
base::FilePath PathForCustomList(const base::FilePath& dir,
                                 const std::string& url);

ListConfig ReadListConfig(const PrefService& local_state,
                          const base::FilePath& dir);

// The lists the updater keeps current: every list that is on.
std::vector<ListUpdater::Source> UpdateSources(const PrefService& local_state,
                                               const base::FilePath& dir);

// Reads every list, newest copy first. Blocks; runs on the engine's sequence.
using ResourceLoader = base::RepeatingCallback<std::string(int resource_id)>;
std::vector<std::string> LoadLists(const ListConfig& config,
                                   const ResourceLoader& load_resource);

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_LIST_CONFIG_H_
