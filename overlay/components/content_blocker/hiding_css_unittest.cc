// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/hiding_css.h"

#include "testing/gtest/include/gtest/gtest.h"

namespace haze::content_blocker {
namespace {

TEST(HazeHidingCssTest, OneRulePerSelector) {
  EXPECT_EQ(HidingCss({".ad", "#banner > div"}),
            ".ad { display: none !important; }\n"
            "#banner > div { display: none !important; }\n");
}

TEST(HazeHidingCssTest, NothingToHide) {
  EXPECT_EQ(HidingCss({}), "");
  EXPECT_EQ(HidingCss({"", "   "}), "");
}

// A selector must not be able to end its rule and start one of its own.
TEST(HazeHidingCssTest, DropsSelectorsThatCouldEscapeTheRule) {
  EXPECT_EQ(HidingCss({".a{} body{display:none", "x}", ".b /* c", ".ok"}),
            ".ok { display: none !important; }\n");
}

}  // namespace
}  // namespace haze::content_blocker
