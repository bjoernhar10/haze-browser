// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_LIST_UPDATER_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_LIST_UPDATER_H_

#include <memory>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/wall_clock_timer.h"
#include "components/prefs/pref_change_registrar.h"
#include "net/base/backoff_entry.h"

class PrefService;

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}  // namespace network

namespace haze::content_blocker {

// Keeps the filter lists on disk current: once a week it asks each list's own
// server for a newer copy with a conditional request, so an unchanged list
// costs a 304 and no download. Failed rounds are retried with exponential
// backoff. The kListUpdatesEnabled pref turns it off; then it makes no
// requests at all. Lives on the UI thread.
class ListUpdater {
 public:
  // A list to keep current, and where its copy lives.
  struct Source {
    std::string url;
    base::FilePath path;
  };
  using SourcesCallback = base::RepeatingCallback<std::vector<Source>()>;

  static constexpr base::TimeDelta kInterval = base::Days(7);

  // `sources` is asked at the start of every round, so lists turned on or
  // added since are included. `on_lists_changed` runs after a round that
  // wrote a new copy of any list.
  ListUpdater(PrefService* local_state,
              scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
              SourcesCallback sources,
              base::RepeatingClosure on_lists_changed);
  ListUpdater(const ListUpdater&) = delete;
  ListUpdater& operator=(const ListUpdater&) = delete;
  ~ListUpdater();

  // Schedules the next round. The first ever start counts as an update: the
  // bundled snapshot is new, and a fresh browser must stay quiet.
  void Start();

  // Fetches the lists that have no copy on disk yet, such as a list the user
  // just added. Does nothing while updates are off.
  void FetchMissing();

 private:
  void Schedule();
  void StartRound(bool only_missing);
  void FetchNext();
  void OnDownloaded(base::FilePath downloaded);
  void OnStored(bool changed);
  void FinishRound();

  const raw_ptr<PrefService> local_state_;
  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  SourcesCallback sources_;
  base::RepeatingClosure on_lists_changed_;

  PrefChangeRegistrar pref_registrar_;
  base::WallClockTimer timer_;
  net::BackoffEntry backoff_;

  // The round in progress.
  bool in_round_ = false;
  bool only_missing_round_ = false;
  std::vector<Source> queue_;
  Source current_;
  std::unique_ptr<network::SimpleURLLoader> loader_;
  bool round_failed_ = false;
  bool round_changed_ = false;

  base::WeakPtrFactory<ListUpdater> weak_factory_{this};
};

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_LIST_UPDATER_H_
