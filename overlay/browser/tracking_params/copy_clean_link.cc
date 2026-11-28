// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/tracking_params/copy_clean_link.h"

#include "base/feature_list.h"
#include "haze/common/haze_features.h"
#include "haze/components/tracking_params/url_cleaner.h"
#include "url/gurl.h"

namespace haze::tracking_params {

bool ShouldOfferCopyCleanLink(const GURL& link) {
  return base::FeatureList::IsEnabled(
             features::kHazeStripTrackingParameters) &&
         link.SchemeIsHTTPOrHTTPS();
}

GURL CleanLinkForClipboard(const GURL& link) {
  return StripTrackingParameters(link).value_or(link);
}

}  // namespace haze::tracking_params
