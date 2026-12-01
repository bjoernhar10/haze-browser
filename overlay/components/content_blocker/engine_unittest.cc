// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/engine.h"

#include <memory>
#include <string_view>

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace haze::content_blocker {
namespace {

using Decision = MatchResult::Decision;

// A small fixed list in the syntax EasyList and uBlock Origin use, one rule
// per behaviour the tests below check.
constexpr std::string_view kList = R"(! Title: Haze test list
||ads.example.com^
@@||ads.example.com/allowed/
||tracker.example^$third-party
/banner/*$image
||cdn.example.net/track.js$script,redirect=noop.js
||important.example^$important
@@||important.example^
||widgets.example^$domain=news.example
||a.github.io^$third-party
||static.example.co.uk^$third-party
example.org##.ad
this is not a rule
)";

constexpr std::string_view kSecondList = "||second-list.example^\n";

// uBlock Origin's resources format: noop.js is "(function() {})();".
constexpr std::string_view kResources = R"([{
  "name": "noop.js",
  "aliases": ["noopjs"],
  "kind": {"mime": "application/javascript"},
  "content": "KGZ1bmN0aW9uKCkge30pKCk7"
}])";

class HazeContentBlockerEngineTest : public testing::Test {
 protected:
  Decision Check(std::string_view url,
                 std::string_view source,
                 ResourceType type = ResourceType::kScript) {
    return engine_->Match(GURL(url), GURL(source), type).decision;
  }

  std::unique_ptr<Engine> engine_ = Engine::Create({kList, kSecondList});
};

TEST_F(HazeContentBlockerEngineTest, BlocksListedHostsAndTheirSubdomains) {
  EXPECT_EQ(Check("https://ads.example.com/a.js", "https://news.example/"),
            Decision::kBlock);
  EXPECT_EQ(Check("https://eu.ads.example.com/a.js", "https://news.example/"),
            Decision::kBlock);
  EXPECT_EQ(Check("http://ads.example.com/", "https://news.example/",
                  ResourceType::kSubdocument),
            Decision::kBlock);
}

TEST_F(HazeContentBlockerEngineTest, AllowsWhatNoRuleMatches) {
  EXPECT_EQ(Check("https://example.com/a.js", "https://news.example/"),
            Decision::kAllow);
  EXPECT_EQ(Check("https://notads.example.com/a.js", "https://news.example/"),
            Decision::kAllow);
}

TEST_F(HazeContentBlockerEngineTest, ExceptionRulesWin) {
  EXPECT_EQ(Check("https://ads.example.com/allowed/a.js",
                  "https://news.example/"),
            Decision::kAllow);
}

TEST_F(HazeContentBlockerEngineTest, ImportantBeatsExceptions) {
  EXPECT_EQ(Check("https://important.example/a.js", "https://news.example/"),
            Decision::kBlock);
}

TEST_F(HazeContentBlockerEngineTest, ThirdPartyOption) {
  EXPECT_EQ(Check("https://tracker.example/t.js", "https://news.example/"),
            Decision::kBlock);
  EXPECT_EQ(Check("https://cdn.tracker.example/t.js",
                  "https://www.tracker.example/"),
            Decision::kAllow);
}

TEST_F(HazeContentBlockerEngineTest, ResourceTypeOption) {
  EXPECT_EQ(Check("https://example.com/banner/1.png", "https://news.example/",
                  ResourceType::kImage),
            Decision::kBlock);
  EXPECT_EQ(Check("https://example.com/banner/1.js", "https://news.example/",
                  ResourceType::kScript),
            Decision::kAllow);
}

TEST_F(HazeContentBlockerEngineTest, DomainOption) {
  EXPECT_EQ(Check("https://widgets.example/w.js", "https://news.example/"),
            Decision::kBlock);
  EXPECT_EQ(Check("https://widgets.example/w.js", "https://blog.example/"),
            Decision::kAllow);
}

// The registrable domain comes from Chromium's Public Suffix List, private
// registries included: two github.io sites are third parties to each other,
// two hosts under example.co.uk are not.
TEST_F(HazeContentBlockerEngineTest, UsesChromiumsPublicSuffixList) {
  EXPECT_EQ(Check("https://a.github.io/x.js", "https://b.github.io/"),
            Decision::kBlock);
  EXPECT_EQ(Check("https://static.example.co.uk/x.js",
                  "https://www.example.co.uk/"),
            Decision::kAllow);
  EXPECT_EQ(Check("https://static.example.co.uk/x.js",
                  "https://www.other.co.uk/"),
            Decision::kBlock);
}

TEST_F(HazeContentBlockerEngineTest, RedirectNeedsItsResource) {
  // Without the resource the rule still blocks.
  EXPECT_EQ(Check("https://cdn.example.net/track.js", "https://news.example/"),
            Decision::kBlock);

  ASSERT_TRUE(engine_->UseResources(kResources));
  MatchResult result =
      engine_->Match(GURL("https://cdn.example.net/track.js"),
                     GURL("https://news.example/"), ResourceType::kScript);
  EXPECT_EQ(result.decision, Decision::kRedirect);
  EXPECT_EQ(result.redirect_url,
            "data:application/javascript;base64,KGZ1bmN0aW9uKCkge30pKCk7");
}

TEST_F(HazeContentBlockerEngineTest, BadResourcesAreRejected) {
  ASSERT_TRUE(engine_->UseResources(kResources));
  EXPECT_FALSE(engine_->UseResources("not json"));
  EXPECT_FALSE(engine_->UseResources(R"([{"name": "x.js"}])"));
  // The earlier resources stay.
  EXPECT_EQ(Check("https://cdn.example.net/track.js", "https://news.example/"),
            Decision::kRedirect);
}

TEST_F(HazeContentBlockerEngineTest, EveryListCounts) {
  EXPECT_EQ(Check("https://second-list.example/a.js", "https://news.example/"),
            Decision::kBlock);
}

TEST_F(HazeContentBlockerEngineTest, InvalidUrlsAreAllowed) {
  EXPECT_EQ(Check("not a url", "https://news.example/"), Decision::kAllow);
  // An invalid source still lets the request itself be matched.
  EXPECT_EQ(Check("https://ads.example.com/a.js", "not a url"),
            Decision::kBlock);
}

TEST_F(HazeContentBlockerEngineTest, EmptyEngineAllowsEverything) {
  std::unique_ptr<Engine> empty = Engine::Create({});
  EXPECT_EQ(empty->Match(GURL("https://ads.example.com/a.js"),
                         GURL("https://news.example/"), ResourceType::kScript)
                .decision,
            Decision::kAllow);
}

TEST_F(HazeContentBlockerEngineTest, InvalidUtf8CostsOnlyThatRule) {
  constexpr char kBroken[] = "||bad\xff.example^\n||good.example^\n";
  std::unique_ptr<Engine> engine = Engine::Create({kBroken});
  EXPECT_EQ(engine->Match(GURL("https://good.example/a.js"),
                          GURL("https://news.example/"), ResourceType::kScript)
                .decision,
            Decision::kBlock);
}

}  // namespace
}  // namespace haze::content_blocker
