// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_TRACKING_PARAMS_PREFS_H_
#define HAZE_COMPONENTS_TRACKING_PARAMS_PREFS_H_

class PrefRegistrySimple;

namespace haze::tracking_params {

// Whether tracking parameters are stripped from top-level navigations.
// "Copy clean link" is an explicit request and works either way.
inline constexpr char kStripEnabledPref[] =
    "haze.tracking_params.strip_enabled";

void RegisterProfilePrefs(PrefRegistrySimple* registry);

}  // namespace haze::tracking_params

#endif  // HAZE_COMPONENTS_TRACKING_PARAMS_PREFS_H_
