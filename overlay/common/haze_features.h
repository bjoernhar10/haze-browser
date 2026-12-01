// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMMON_HAZE_FEATURES_H_
#define HAZE_COMMON_HAZE_FEATURES_H_

#include "base/feature_list.h"

namespace haze::features {

// Strips tracking parameters from top-level navigations and adds "Copy clean
// link" to the link context menu. The haze.tracking_params.strip_enabled pref
// turns the stripping off per profile.
BASE_DECLARE_FEATURE(kHazeStripTrackingParameters);

// Blocks requests that match the bundled filter lists, in main frames, frames
// and workers. The HAZE_CONTENT_BLOCKER content setting turns it off per site.
BASE_DECLARE_FEATURE(kHazeContentBlocker);

}  // namespace haze::features

#endif  // HAZE_COMMON_HAZE_FEATURES_H_
