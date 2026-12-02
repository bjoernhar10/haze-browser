// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_SHARED_ENGINE_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_SHARED_ENGINE_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/threading/sequence_bound.h"
#include "haze/components/content_blocker/engine.h"

class GURL;

namespace haze::content_blocker {

// The one Engine every profile, tab and worker matches against. It lives on a
// sequence of its own: building it from the lists takes a while, and a match
// must never wait for the UI thread or block it.
class SharedEngine {
 public:
  // Returns the filter lists' text. Runs on the engine's sequence.
  using ListsLoader = base::OnceCallback<std::vector<std::string>()>;
  using MatchCallback = base::OnceCallback<void(MatchResult)>;
  using CosmeticCallback = base::OnceCallback<void(CosmeticResources)>;
  using SelectorsCallback =
      base::OnceCallback<void(std::vector<std::string>)>;

  SharedEngine();
  SharedEngine(const SharedEngine&) = delete;
  SharedEngine& operator=(const SharedEngine&) = delete;
  ~SharedEngine();

  // Builds a new engine from the lists `loader` returns and then replaces the
  // current one; call it once per list update. Matches asked for after this
  // call wait for the new engine, so nothing slips through while it builds.
  void Update(ListsLoader loader);

  // Answers on the calling sequence. Until the first Update(), everything is
  // allowed.
  void Match(const GURL& url,
             const GURL& source_url,
             ResourceType type,
             MatchCallback callback) const;

  // Engine::UrlCosmeticResources() and Engine::HiddenClassIdSelectors(),
  // answered on the calling sequence; empty until the first Update().
  void GetCosmeticResources(const GURL& url, CosmeticCallback callback) const;
  void GetHiddenClassIdSelectors(std::vector<std::string> classes,
                                 std::vector<std::string> ids,
                                 std::vector<std::string> exceptions,
                                 SelectorsCallback callback) const;

 private:
  class Holder;

  base::SequenceBound<Holder> holder_;
};

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_SHARED_ENGINE_H_
