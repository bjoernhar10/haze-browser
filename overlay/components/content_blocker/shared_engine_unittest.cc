// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/shared_engine.h"

#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace haze::content_blocker {
namespace {

using Decision = MatchResult::Decision;

SharedEngine::ListsLoader Lists(std::vector<std::string> lists) {
  return base::BindOnce([](std::vector<std::string> lists) { return lists; },
                        std::move(lists));
}

class HazeContentBlockerSharedEngineTest : public testing::Test {
 protected:
  Decision Check(const char* url) {
    base::test::TestFuture<MatchResult> result;
    engine_.Match(GURL(url), GURL("https://news.example/"),
                  ResourceType::kScript, result.GetCallback());
    return result.Get().decision;
  }

  base::test::TaskEnvironment task_environment_;
  SharedEngine engine_;
};

TEST_F(HazeContentBlockerSharedEngineTest, AllowsEverythingBeforeTheFirstUpdate) {
  EXPECT_EQ(Check("https://ads.example/a.js"), Decision::kAllow);
}

TEST_F(HazeContentBlockerSharedEngineTest, MatchesAfterAnUpdate) {
  engine_.Update(Lists({"||ads.example^\n"}));
  EXPECT_EQ(Check("https://ads.example/a.js"), Decision::kBlock);
  EXPECT_EQ(Check("https://cdn.example/a.js"), Decision::kAllow);
}

// A match asked for right after Update() must wait for the new engine, not
// slip through on the old one.
TEST_F(HazeContentBlockerSharedEngineTest, MatchesWaitForAPendingUpdate) {
  engine_.Update(Lists({"||ads.example^\n"}));
  base::test::TestFuture<MatchResult> result;
  engine_.Match(GURL("https://ads.example/a.js"), GURL("https://news.example/"),
                ResourceType::kScript, result.GetCallback());
  EXPECT_EQ(result.Get().decision, Decision::kBlock);
}

TEST_F(HazeContentBlockerSharedEngineTest, AnUpdateReplacesTheLists) {
  engine_.Update(Lists({"||ads.example^\n"}));
  engine_.Update(Lists({"||tracker.example^\n"}));
  EXPECT_EQ(Check("https://ads.example/a.js"), Decision::kAllow);
  EXPECT_EQ(Check("https://tracker.example/t.js"), Decision::kBlock);
}

}  // namespace
}  // namespace haze::content_blocker
