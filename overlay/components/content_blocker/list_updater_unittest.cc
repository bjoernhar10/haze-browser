// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/list_updater.h"

#include <optional>
#include <string>
#include <vector>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/test/task_environment.h"
#include "components/prefs/testing_pref_service.h"
#include "haze/components/content_blocker/prefs.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/test/test_url_loader_factory.h"
#include "services/network/test/test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace haze::content_blocker {
namespace {

constexpr char kListA[] = "https://lists.test/a.txt";
constexpr char kListB[] = "https://lists.test/b.txt";

// Past the weekly date with any jitter.
constexpr base::TimeDelta kAWeekLater = base::Days(7) + base::Hours(7);

class HazeListUpdaterTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    prefs::RegisterLocalStatePrefs(local_state_.registry());
    network_.SetInterceptor(base::BindRepeating(
        [](std::vector<network::ResourceRequest>* seen,
           const network::ResourceRequest& request) {
          seen->push_back(request);
        },
        &requests_));
    updater_ = std::make_unique<ListUpdater>(
        &local_state_, network_.GetSafeWeakWrapper(),
        base::BindRepeating(&HazeListUpdaterTest::Sources,
                            base::Unretained(this)),
        base::BindRepeating([](int* changes) { ++*changes; }, &changes_));
  }

  std::vector<ListUpdater::Source> Sources() {
    std::vector<ListUpdater::Source> sources;
    for (const std::string& url : urls_) {
      sources.push_back({url, PathFor(url)});
    }
    return sources;
  }

  base::FilePath PathFor(const std::string& url) {
    return dir_.GetPath().AppendASCII(url.substr(url.rfind('/') + 1));
  }

  std::string Read(const std::string& url) {
    std::string text;
    base::ReadFileToString(PathFor(url), &text);
    return text;
  }

  void Respond(const std::string& url,
               net::HttpStatusCode status,
               const std::string& body,
               const std::string& etag = "") {
    auto head = network::CreateURLResponseHead(status);
    if (!etag.empty()) {
      head->headers->AddHeader("ETag", etag);
    }
    network_.AddResponse(GURL(url), std::move(head), body,
                         network::URLLoaderCompletionStatus(net::OK));
  }

  std::optional<std::string> Header(size_t request, const char* name) {
    return requests_.at(request).headers.GetHeader(name);
  }

  base::test::TaskEnvironment task_environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
  base::ScopedTempDir dir_;
  TestingPrefServiceSimple local_state_;
  network::TestURLLoaderFactory network_;
  std::vector<network::ResourceRequest> requests_;
  std::vector<std::string> urls_ = {kListA, kListB};
  int changes_ = 0;
  std::unique_ptr<ListUpdater> updater_;
};

// The bundled snapshot is new on the first start, and a fresh browser must
// make no requests on its own.
TEST_F(HazeListUpdaterTest, QuietForTheFirstWeek) {
  updater_->Start();
  task_environment_.FastForwardBy(base::Days(7) - base::Minutes(1));
  EXPECT_EQ(network_.total_requests(), 0u);
}

TEST_F(HazeListUpdaterTest, AWeeklyRoundStoresNewLists) {
  Respond(kListA, net::HTTP_OK, "||ads.test^\n", "\"a1\"");
  Respond(kListB, net::HTTP_OK, "! Title: B\n||b.test^\n");
  updater_->Start();
  task_environment_.FastForwardBy(kAWeekLater);

  EXPECT_EQ(Read(kListA), "||ads.test^\n");
  EXPECT_EQ(Read(kListB), "! Title: B\n||b.test^\n");
  EXPECT_EQ(changes_, 1);
  // No cookies go with the requests.
  EXPECT_EQ(requests_.at(0).credentials_mode,
            network::mojom::CredentialsMode::kOmit);
}

TEST_F(HazeListUpdaterTest, AsksConditionallyAndKeepsAnUnchangedList) {
  Respond(kListA, net::HTTP_OK, "||ads.test^\n", "\"a1\"");
  urls_ = {kListA};
  updater_->Start();
  task_environment_.FastForwardBy(kAWeekLater);
  ASSERT_EQ(changes_, 1);

  Respond(kListA, net::HTTP_NOT_MODIFIED, "");
  task_environment_.FastForwardBy(kAWeekLater);
  ASSERT_EQ(requests_.size(), 2u);
  EXPECT_EQ(Header(1, net::HttpRequestHeaders::kIfNoneMatch), "\"a1\"");
  EXPECT_EQ(Read(kListA), "||ads.test^\n");
  EXPECT_EQ(changes_, 1);
}

TEST_F(HazeListUpdaterTest, RetriesAFailedRoundWithBackoff) {
  urls_ = {kListA};
  Respond(kListA, net::HTTP_SERVICE_UNAVAILABLE, "");
  updater_->Start();
  task_environment_.FastForwardBy(kAWeekLater);
  ASSERT_EQ(requests_.size(), 1u);

  // The first retry is about a minute later, not a week.
  Respond(kListA, net::HTTP_OK, "||ads.test^\n");
  task_environment_.FastForwardBy(base::Minutes(2));
  EXPECT_EQ(requests_.size(), 2u);
  EXPECT_EQ(Read(kListA), "||ads.test^\n");
}

TEST_F(HazeListUpdaterTest, AnErrorPageIsNotAList) {
  urls_ = {kListA};
  Respond(kListA, net::HTTP_OK, "<!doctype html><title>Login</title>");
  updater_->Start();
  task_environment_.FastForwardBy(kAWeekLater);
  EXPECT_FALSE(base::PathExists(PathFor(kListA)));
  EXPECT_EQ(changes_, 0);
}

TEST_F(HazeListUpdaterTest, TheOffSwitchStopsAllRequests) {
  local_state_.SetBoolean(prefs::kListUpdatesEnabled, false);
  updater_->Start();
  task_environment_.FastForwardBy(base::Days(60));
  updater_->FetchMissing();
  task_environment_.RunUntilIdle();
  EXPECT_EQ(network_.total_requests(), 0u);
}

TEST_F(HazeListUpdaterTest, TurningUpdatesOffEndsTheSchedule) {
  updater_->Start();
  local_state_.SetBoolean(prefs::kListUpdatesEnabled, false);
  task_environment_.FastForwardBy(base::Days(30));
  EXPECT_EQ(network_.total_requests(), 0u);
}

// A list the user adds is fetched right away, without the others.
TEST_F(HazeListUpdaterTest, FetchesOnlyMissingListsAtOnce) {
  ASSERT_TRUE(base::WriteFile(PathFor(kListA), "||ads.test^\n"));
  Respond(kListB, net::HTTP_OK, "||b.test^\n");
  updater_->Start();
  updater_->FetchMissing();
  task_environment_.RunUntilIdle();
  ASSERT_EQ(requests_.size(), 1u);
  EXPECT_EQ(requests_[0].url, GURL(kListB));
  EXPECT_EQ(Read(kListB), "||b.test^\n");
  EXPECT_EQ(changes_, 1);
}

}  // namespace
}  // namespace haze::content_blocker
