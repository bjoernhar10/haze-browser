// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/content_blocker/shields_tab_helper.h"

#include "base/feature_list.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/page_action/page_action_controller.h"
#include "chrome/browser/ui/tabs/public/tab_features.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/page.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "haze/app/grit/haze_strings.h"
#include "haze/common/haze_features.h"
#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"

namespace haze::content_blocker {

namespace {

HostContentSettingsMap* SettingsFor(content::WebContents* web_contents) {
  return HostContentSettingsMapFactory::GetForProfile(
      Profile::FromBrowserContext(web_contents->GetBrowserContext()));
}

}  // namespace

ShieldsTabHelper::ShieldsTabHelper(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<ShieldsTabHelper>(*web_contents) {}

ShieldsTabHelper::~ShieldsTabHelper() = default;

// static
void ShieldsTabHelper::OnRequestBlocked(content::GlobalRenderFrameHostId frame) {
  content::RenderFrameHost* host = content::RenderFrameHost::FromID(frame);
  if (!host || !host->GetPage().IsPrimary()) {
    return;
  }
  content::WebContents* web_contents =
      content::WebContents::FromRenderFrameHost(host);
  ShieldsTabHelper::CreateForWebContents(web_contents);
  ShieldsTabHelper* helper = ShieldsTabHelper::FromWebContents(web_contents);
  ++helper->blocked_count_;
  helper->UpdatePageAction();
}

bool ShieldsTabHelper::IsBlockingOnForSite() const {
  const GURL& url = web_contents()->GetPrimaryMainFrame()->GetLastCommittedURL();
  return SettingsFor(web_contents())
             ->GetContentSetting(url, url,
                                 ContentSettingsType::HAZE_CONTENT_BLOCKER) !=
         CONTENT_SETTING_ALLOW;
}

// The change applies from the next load on, so the page loads again.
void ShieldsTabHelper::SetBlockingOnForSite(bool on) {
  if (on == IsBlockingOnForSite()) {
    return;
  }
  const GURL& url = web_contents()->GetPrimaryMainFrame()->GetLastCommittedURL();
  SettingsFor(web_contents())
      ->SetContentSettingDefaultScope(
          url, url, ContentSettingsType::HAZE_CONTENT_BLOCKER,
          on ? CONTENT_SETTING_DEFAULT : CONTENT_SETTING_ALLOW);
  web_contents()->GetController().Reload(content::ReloadType::NORMAL,
                                         /*check_for_repost=*/true);
}

void ShieldsTabHelper::PrimaryPageChanged(content::Page& page) {
  blocked_count_ = 0;
  UpdatePageAction();
}

void ShieldsTabHelper::UpdatePageAction() {
  tabs::TabInterface* tab = tabs::TabInterface::MaybeGetFromContents(
      web_contents());
  if (!tab || !tab->GetTabFeatures()) {
    return;
  }
  page_actions::PageActionController* controller =
      tab->GetTabFeatures()->page_action_controller();
  if (!controller) {
    return;
  }
  const GURL& url = web_contents()->GetPrimaryMainFrame()->GetLastCommittedURL();
  if (!base::FeatureList::IsEnabled(features::kHazeContentBlocker) ||
      !url.SchemeIsHTTPOrHTTPS()) {
    controller->Hide(kActionHazeShields);
    return;
  }
  controller->Show(kActionHazeShields);
  controller->OverrideTooltip(
      kActionHazeShields,
      l10n_util::GetPluralStringFUTF16(IDS_HAZE_SHIELDS_BLOCKED_COUNT,
                                       blocked_count_));
  // The count sits next to the shield once there is something to count.
  if (blocked_count_ > 0) {
    controller->OverrideText(kActionHazeShields,
                             base::NumberToString16(blocked_count_));
    controller->ShowSuggestionChip(kActionHazeShields);
  } else {
    controller->ClearOverrideText(kActionHazeShields);
    controller->HideSuggestionChip(kActionHazeShields);
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(ShieldsTabHelper);

}  // namespace haze::content_blocker
