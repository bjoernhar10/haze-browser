// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/list_config.h"

#include <string>
#include <vector>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "components/prefs/testing_pref_service.h"
#include "haze/components/content_blocker/prefs.h"
#include "haze/third_party/filter_lists/catalog.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace haze::content_blocker {
namespace {

class HazeListConfigTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(dir_.CreateUniqueTempDir());
    prefs::RegisterLocalStatePrefs(local_state_.registry());
  }

  base::ScopedTempDir dir_;
  TestingPrefServiceSimple local_state_;
};

TEST_F(HazeListConfigTest, AllDefaultListsAreOnByDefault) {
  ListConfig config = ReadListConfig(local_state_, dir_.GetPath());
  EXPECT_EQ(config.lists.size(), std::size(filter_lists::kDefaultLists));
  EXPECT_EQ(UpdateSources(local_state_, dir_.GetPath()).size(),
            std::size(filter_lists::kDefaultLists));
}

TEST_F(HazeListConfigTest, ATurnedOffListIsNeitherLoadedNorUpdated) {
  base::ListValue disabled;
  disabled.Append("easylist");
  local_state_.SetList(prefs::kDisabledLists, std::move(disabled));
  for (const ListUpdater::Source& source :
       UpdateSources(local_state_, dir_.GetPath())) {
    EXPECT_NE(source.url, "https://easylist.to/easylist/easylist.txt");
  }
  EXPECT_EQ(ReadListConfig(local_state_, dir_.GetPath()).lists.size(),
            std::size(filter_lists::kDefaultLists) - 1);
}

TEST_F(HazeListConfigTest, CustomListsMustBeHttp) {
  base::ListValue urls;
  urls.Append("https://example.test/list.txt");
  urls.Append("file:///etc/passwd");
  urls.Append("javascript:alert(1)");
  local_state_.SetList(prefs::kCustomListUrls, std::move(urls));
  std::vector<ListUpdater::Source> sources =
      UpdateSources(local_state_, dir_.GetPath());
  ASSERT_EQ(sources.size(), std::size(filter_lists::kDefaultLists) + 1);
  EXPECT_EQ(sources.back().url, "https://example.test/list.txt");
}

// The file name must not reveal what the user subscribed to.
TEST_F(HazeListConfigTest, CustomListFilesDoNotNameTheUrl) {
  base::FilePath path =
      PathForCustomList(dir_.GetPath(), "https://secret.example/list.txt");
  EXPECT_EQ(path.DirName(), dir_.GetPath());
  EXPECT_EQ(path.BaseName().AsUTF8Unsafe().find("secret"), std::string::npos);
}

TEST_F(HazeListConfigTest, LoadsTheDownloadedCopyBeforeTheBundledOne) {
  base::ListValue urls;
  urls.Append("https://example.test/list.txt");
  local_state_.SetList(prefs::kCustomListUrls, std::move(urls));
  local_state_.SetString(prefs::kCustomRules, "||mine.test^\n");
  const filter_lists::DefaultList& first = filter_lists::kDefaultLists[0];
  ASSERT_TRUE(base::WriteFile(PathForDefaultList(dir_.GetPath(), first.id),
                              "||downloaded.test^\n"));

  ListConfig config = ReadListConfig(local_state_, dir_.GetPath());
  std::vector<std::string> lists = LoadLists(
      config, base::BindRepeating([](int id) {
        return "! bundled " + base::NumberToString(id) + "\n";
      }));

  // The first list from disk, the other defaults bundled, the custom list
  // not yet downloaded (skipped), and the user's rules last.
  ASSERT_EQ(lists.size(), std::size(filter_lists::kDefaultLists) + 1);
  EXPECT_EQ(lists.front(), "||downloaded.test^\n");
  EXPECT_EQ(lists[1], "! bundled " +
                          base::NumberToString(
                              filter_lists::kDefaultLists[1].resource_id) +
                          "\n");
  EXPECT_EQ(lists.back(), "||mine.test^\n");
}

}  // namespace
}  // namespace haze::content_blocker
