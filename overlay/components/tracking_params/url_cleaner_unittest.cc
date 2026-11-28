// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/tracking_params/url_cleaner.h"

#include <optional>
#include <string>

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace haze::tracking_params {
namespace {

// The cleaned spec, or "unchanged" when nothing was removed.
std::string Clean(const char* spec) {
  std::optional<GURL> cleaned = StripTrackingParameters(GURL(spec));
  return cleaned ? cleaned->spec() : "unchanged";
}

TEST(HazeUrlCleanerTest, RemovesTrackingParameters) {
  EXPECT_EQ(Clean("https://example.com/a?fbclid=abc&id=1"),
            "https://example.com/a?id=1");
  EXPECT_EQ(Clean("https://example.com/a?id=1&gclid=x&msclkid=y"),
            "https://example.com/a?id=1");
  EXPECT_EQ(Clean("https://example.com/?dclid=1&mc_eid=2&igshid=3&yclid=4"
                  "&twclid=5&_hsenc=6&_hsmi=7&q=haze"),
            "https://example.com/?q=haze");
}

TEST(HazeUrlCleanerTest, UtmPrefixMatchesEveryUtmParameter) {
  EXPECT_EQ(Clean("https://example.com/?utm_source=a&utm_medium=b"
                  "&utm_campaign=c&utm_whatever=d&page=2"),
            "https://example.com/?page=2");
}

TEST(HazeUrlCleanerTest, DropsTheQuestionMarkWhenNothingIsLeft) {
  EXPECT_EQ(Clean("https://example.com/path?utm_source=x&fbclid=y"),
            "https://example.com/path");
}

TEST(HazeUrlCleanerTest, KeepsTheFragment) {
  EXPECT_EQ(Clean("https://example.com/?fbclid=1#utm_source=in-fragment"),
            "https://example.com/#utm_source=in-fragment");
  EXPECT_EQ(Clean("https://example.com/?a=1&gclid=2#top"),
            "https://example.com/?a=1#top");
}

TEST(HazeUrlCleanerTest, KeepsEverythingOutsideTheQuery) {
  EXPECT_EQ(Clean("https://user:pw@example.com:8443/p/utm_source/x?fbclid=1"),
            "https://user:pw@example.com:8443/p/utm_source/x");
}

TEST(HazeUrlCleanerTest, KeepsOtherParametersByteForByteAndInOrder) {
  EXPECT_EQ(Clean("https://example.com/?z=%2F%20&fbclid=1&a=b+c&m=%E2%9C%93"),
            "https://example.com/?z=%2F%20&a=b+c&m=%E2%9C%93");
}

TEST(HazeUrlCleanerTest, LeavesUrlsWithoutTrackingAlone) {
  EXPECT_EQ(Clean("https://example.com/?id=1&q=fbclid"), "unchanged");
  EXPECT_EQ(Clean("https://example.com/"), "unchanged");
  EXPECT_EQ(Clean("https://example.com/?"), "unchanged");
}

TEST(HazeUrlCleanerTest, OnlyTouchesHttpAndHttps) {
  EXPECT_EQ(Clean("http://example.com/?fbclid=1"), "http://example.com/");
  EXPECT_EQ(Clean("ftp://example.com/?fbclid=1"), "unchanged");
  EXPECT_EQ(Clean("file:///tmp/a.html?fbclid=1"), "unchanged");
  EXPECT_EQ(Clean("chrome://settings/?fbclid=1"), "unchanged");
}

TEST(HazeUrlCleanerTest, EncodedNames) {
  // %5F is "_": the decoded name is utm_source.
  EXPECT_EQ(Clean("https://example.com/?utm%5Fsource=x&a=1"),
            "https://example.com/?a=1");
  EXPECT_EQ(Clean("https://example.com/?%66%62%63%6C%69%64=x&a=1"),
            "https://example.com/?a=1");
  // An encoded "=" or "&" belongs to the name, as it does for the server:
  // these are parameters called "fbclid=1" and "a&gclid", not tracking ones.
  EXPECT_EQ(Clean("https://example.com/?fbclid%3D1&a%26gclid=2"), "unchanged");
}

TEST(HazeUrlCleanerTest, EncodedValuesDoNotMatter) {
  EXPECT_EQ(Clean("https://example.com/?fbclid=%26a%3D1&b=2"),
            "https://example.com/?b=2");
}

TEST(HazeUrlCleanerTest, DuplicateKeys) {
  // Every copy of a tracking parameter goes; repeated ordinary ones stay.
  EXPECT_EQ(Clean("https://example.com/?fbclid=1&a=1&fbclid=2&a=2"),
            "https://example.com/?a=1&a=2");
}

TEST(HazeUrlCleanerTest, EmptyValues) {
  EXPECT_EQ(Clean("https://example.com/?fbclid=&a=1"),
            "https://example.com/?a=1");
  EXPECT_EQ(Clean("https://example.com/?a=1&gclid"),
            "https://example.com/?a=1");
  EXPECT_EQ(Clean("https://example.com/?a=&b"), "unchanged");
}

TEST(HazeUrlCleanerTest, EmptyPiecesStayWhereTheyWere) {
  // Only the tracking parameter and its own "&" go; an empty piece the page
  // had is kept, which parses the same.
  EXPECT_EQ(Clean("https://example.com/?a=1&&fbclid=2&b=3"),
            "https://example.com/?a=1&&b=3");
  EXPECT_EQ(Clean("https://example.com/?fbclid=1&&"),
            "https://example.com/");
}

TEST(HazeUrlCleanerTest, LooksLikeTrackingButIsNot) {
  EXPECT_EQ(Clean("https://example.com/?utm=1"), "unchanged");
  EXPECT_EQ(Clean("https://example.com/?utm_=1"), "unchanged");
  EXPECT_EQ(Clean("https://example.com/?utmost=1"), "unchanged");
  EXPECT_EQ(Clean("https://example.com/?xfbclid=1&fbclid_count=2"),
            "unchanged");
  EXPECT_EQ(Clean("https://example.com/?my_utm_source=1"), "unchanged");
  EXPECT_EQ(Clean("https://example.com/?gclid2=1&clid=2&ref=3"), "unchanged");
  // Matching is case-sensitive, like the trackers that set these names.
  EXPECT_EQ(Clean("https://example.com/?FBCLID=1&Utm_Source=2"), "unchanged");
  // "+" is a space in a query, not part of a name.
  EXPECT_EQ(Clean("https://example.com/?utm+source=1"), "unchanged");
}

TEST(HazeUrlCleanerTest, IsTrackingParameter) {
  EXPECT_TRUE(IsTrackingParameter("fbclid"));
  EXPECT_TRUE(IsTrackingParameter("utm_content"));
  EXPECT_FALSE(IsTrackingParameter("utm_"));
  EXPECT_FALSE(IsTrackingParameter(""));
  EXPECT_FALSE(IsTrackingParameter("id"));
}

}  // namespace
}  // namespace haze::tracking_params
