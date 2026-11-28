// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/tracking_params/tracking_params_navigation_throttle.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "components/prefs/pref_service.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/navigation_throttle_registry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/restore_type.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "haze/common/haze_features.h"
#include "haze/components/tracking_params/prefs.h"
#include "haze/components/tracking_params/url_cleaner.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"

namespace haze::tracking_params {

namespace {

void OpenUrl(base::WeakPtr<content::WebContents> web_contents,
             const content::OpenURLParams& params) {
  if (web_contents) {
    web_contents->OpenURL(params, /*navigation_handle_callback=*/{});
  }
}

}  // namespace

// static
void TrackingParamsNavigationThrottle::MaybeCreateAndAdd(
    content::NavigationThrottleRegistry& registry) {
  if (!base::FeatureList::IsEnabled(
          features::kHazeStripTrackingParameters)) {
    return;
  }
  content::NavigationHandle& handle = registry.GetNavigationHandle();
  if (!handle.IsInPrimaryMainFrame()) {
    return;
  }
  PrefService* prefs =
      user_prefs::UserPrefs::Get(handle.GetWebContents()->GetBrowserContext());
  if (!prefs->GetBoolean(kStripEnabledPref)) {
    return;
  }
  registry.AddThrottle(
      std::make_unique<TrackingParamsNavigationThrottle>(registry));
}

TrackingParamsNavigationThrottle::TrackingParamsNavigationThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry) {}

TrackingParamsNavigationThrottle::~TrackingParamsNavigationThrottle() = default;

content::NavigationThrottle::ThrottleCheckResult
TrackingParamsNavigationThrottle::WillStartRequest() {
  return RestartIfTracked();
}

content::NavigationThrottle::ThrottleCheckResult
TrackingParamsNavigationThrottle::WillRedirectRequest() {
  return RestartIfTracked();
}

const char* TrackingParamsNavigationThrottle::GetNameForLogging() {
  return "TrackingParamsNavigationThrottle";
}

content::NavigationThrottle::ThrottleCheckResult
TrackingParamsNavigationThrottle::RestartIfTracked() {
  content::NavigationHandle* handle = navigation_handle();
  if (handle->IsPost() ||
      handle->GetReloadType() != content::ReloadType::NONE ||
      handle->IsHistory() ||
      handle->GetRestoreType() != content::RestoreType::kNotRestored) {
    return PROCEED;
  }
  std::optional<GURL> clean = StripTrackingParameters(handle->GetURL());
  if (!clean) {
    return PROCEED;
  }

  content::OpenURLParams params(
      *clean, content::Referrer(handle->GetReferrer()),
      handle->GetFrameTreeNodeId(), WindowOpenDisposition::kCurrentTab,
      handle->GetPageTransition(), handle->IsRendererInitiated());
  params.initiator_origin = handle->GetInitiatorOrigin();
  params.initiator_frame_token = handle->GetInitiatorFrameToken();
  params.initiator_process_id = handle->GetInitiatorProcessId().value();
  params.user_gesture = handle->HasUserGesture();

  // Navigating from inside a throttle callback is not allowed; the clean
  // navigation starts once this one has been cancelled.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&OpenUrl, handle->GetWebContents()->GetWeakPtr(),
                                std::move(params)));
  return CANCEL_AND_IGNORE;
}

}  // namespace haze::tracking_params
