// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/shared_engine.h"

#include <string_view>
#include <utility>

#include "base/task/thread_pool.h"
#include "url/gurl.h"

namespace haze::content_blocker {

class SharedEngine::Holder {
 public:
  Holder() = default;
  Holder(const Holder&) = delete;
  Holder& operator=(const Holder&) = delete;
  ~Holder() = default;

  void Update(ListsLoader loader) {
    std::vector<std::string> lists = std::move(loader).Run();
    std::vector<std::string_view> views(lists.begin(), lists.end());
    engine_ = Engine::Create(views);
  }

  MatchResult Match(const GURL& url,
                    const GURL& source_url,
                    ResourceType type) const {
    return engine_ ? engine_->Match(url, source_url, type) : MatchResult();
  }

  CosmeticResources GetCosmeticResources(const GURL& url) const {
    return engine_ ? engine_->UrlCosmeticResources(url) : CosmeticResources();
  }

  std::vector<std::string> GetHiddenClassIdSelectors(
      std::vector<std::string> classes,
      std::vector<std::string> ids,
      std::vector<std::string> exceptions) const {
    return engine_ ? engine_->HiddenClassIdSelectors(std::move(classes),
                                                     std::move(ids),
                                                     std::move(exceptions))
                   : std::vector<std::string>();
  }

 private:
  std::unique_ptr<Engine> engine_;
};

// USER_BLOCKING: page loads wait for the answers. MayBlock: building reads the
// lists from disk.
SharedEngine::SharedEngine()
    : holder_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_BLOCKING,
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN})) {}

SharedEngine::~SharedEngine() = default;

void SharedEngine::Update(ListsLoader loader) {
  holder_.AsyncCall(&Holder::Update).WithArgs(std::move(loader));
}

void SharedEngine::Match(const GURL& url,
                         const GURL& source_url,
                         ResourceType type,
                         MatchCallback callback) const {
  holder_.AsyncCall(&Holder::Match)
      .WithArgs(url, source_url, type)
      .Then(std::move(callback));
}

void SharedEngine::GetCosmeticResources(const GURL& url,
                                        CosmeticCallback callback) const {
  holder_.AsyncCall(&Holder::GetCosmeticResources)
      .WithArgs(url)
      .Then(std::move(callback));
}

void SharedEngine::GetHiddenClassIdSelectors(
    std::vector<std::string> classes,
    std::vector<std::string> ids,
    std::vector<std::string> exceptions,
    SelectorsCallback callback) const {
  holder_.AsyncCall(&Holder::GetHiddenClassIdSelectors)
      .WithArgs(std::move(classes), std::move(ids), std::move(exceptions))
      .Then(std::move(callback));
}

}  // namespace haze::content_blocker
