// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_TRACKING_PARAMS_COPY_CLEAN_LINK_H_
#define HAZE_BROWSER_TRACKING_PARAMS_COPY_CLEAN_LINK_H_

class GURL;

namespace haze::tracking_params {

// Whether the link context menu offers "Copy clean link" for `link`: web links
// only, while kHazeStripTrackingParameters is on. The entry is there whether or
// not the link carries a tracking parameter, so the menu does not change shape
// from link to link.
bool ShouldOfferCopyCleanLink(const GURL& link);

// `link` without its tracking parameters, or `link` itself if it has none.
// Works whatever the strip pref says: copying a clean link is an explicit
// request.
GURL CleanLinkForClipboard(const GURL& link);

}  // namespace haze::tracking_params

#endif  // HAZE_BROWSER_TRACKING_PARAMS_COPY_CLEAN_LINK_H_
