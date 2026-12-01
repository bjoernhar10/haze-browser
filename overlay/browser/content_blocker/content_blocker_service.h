// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_CONTENT_BLOCKER_CONTENT_BLOCKER_SERVICE_H_
#define HAZE_BROWSER_CONTENT_BLOCKER_CONTENT_BLOCKER_SERVICE_H_

#include <memory>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/no_destructor.h"
#include "components/prefs/pref_change_registrar.h"
#include "haze/components/content_blocker/shared_engine.h"

namespace haze::content_blocker {

class ListUpdater;

// The browser's one content blocker: the shared engine, the weekly list
// updater, and the prefs that decide what the engine is built from. Created
// the first time a page needs it, so a browser that loads nothing does
// nothing. Lives on the UI thread until shutdown.
class ContentBlockerService {
 public:
  static ContentBlockerService& Get();

  ContentBlockerService(const ContentBlockerService&) = delete;
  ContentBlockerService& operator=(const ContentBlockerService&) = delete;

  const SharedEngine& engine() const { return engine_; }

  // Builds the engine from `lists` only, and stops following the prefs.
  void SetListsForTesting(std::vector<std::string> lists);

 private:
  friend class base::NoDestructor<ContentBlockerService>;

  ContentBlockerService();
  ~ContentBlockerService();

  // Rebuilds the engine from the lists the prefs name.
  void Rebuild();
  void OnCustomListsChanged();

  const base::FilePath lists_dir_;
  SharedEngine engine_;
  std::unique_ptr<ListUpdater> updater_;
  PrefChangeRegistrar pref_registrar_;
};

}  // namespace haze::content_blocker

#endif  // HAZE_BROWSER_CONTENT_BLOCKER_CONTENT_BLOCKER_SERVICE_H_
