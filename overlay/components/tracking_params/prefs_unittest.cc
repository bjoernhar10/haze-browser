// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/tracking_params/prefs.h"

#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace haze::tracking_params {
namespace {

TEST(HazeTrackingParamsPrefsTest, StrippingIsOnByDefault) {
  TestingPrefServiceSimple prefs;
  RegisterProfilePrefs(prefs.registry());
  EXPECT_TRUE(prefs.GetBoolean(kStripEnabledPref));
  EXPECT_STREQ(kStripEnabledPref, "haze.tracking_params.strip_enabled");
}

TEST(HazeTrackingParamsPrefsTest, TurningItOffSticks) {
  TestingPrefServiceSimple prefs;
  RegisterProfilePrefs(prefs.registry());
  prefs.SetBoolean(kStripEnabledPref, false);
  EXPECT_FALSE(prefs.GetBoolean(kStripEnabledPref));
}

}  // namespace
}  // namespace haze::tracking_params
