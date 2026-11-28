// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_TRACKING_PARAMS_TRACKING_PARAMS_NAVIGATION_THROTTLE_H_
#define HAZE_BROWSER_TRACKING_PARAMS_TRACKING_PARAMS_NAVIGATION_THROTTLE_H_

#include "content/public/browser/navigation_throttle.h"

namespace content {
class NavigationThrottleRegistry;
}  // namespace content

namespace haze::tracking_params {

// Keeps tracking parameters (tracking_params.list) out of top-level
// navigations. A throttle cannot rewrite a navigation's URL, so when the URL,
// or a redirect target, carries one, this cancels the navigation before the
// request goes out and starts the same navigation again with the clean URL:
// same frame, referrer, initiator, transition and user gesture.
//
// Left alone: subframes, POSTs, reloads and history navigations. A reload or
// back/forward goes to an entry that is already clean unless the user turned
// stripping off when it was created, and respecting that is the point.
class TrackingParamsNavigationThrottle : public content::NavigationThrottle {
 public:
  // Adds the throttle to primary main frame navigations when the feature and
  // the profile's haze.tracking_params.strip_enabled pref are on.
  static void MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry);

  explicit TrackingParamsNavigationThrottle(
      content::NavigationThrottleRegistry& registry);
  TrackingParamsNavigationThrottle(const TrackingParamsNavigationThrottle&) =
      delete;
  TrackingParamsNavigationThrottle& operator=(
      const TrackingParamsNavigationThrottle&) = delete;
  ~TrackingParamsNavigationThrottle() override;

  // content::NavigationThrottle:
  ThrottleCheckResult WillStartRequest() override;
  ThrottleCheckResult WillRedirectRequest() override;
  const char* GetNameForLogging() override;

 private:
  ThrottleCheckResult RestartIfTracked();
};

}  // namespace haze::tracking_params

#endif  // HAZE_BROWSER_TRACKING_PARAMS_TRACKING_PARAMS_NAVIGATION_THROTTLE_H_
