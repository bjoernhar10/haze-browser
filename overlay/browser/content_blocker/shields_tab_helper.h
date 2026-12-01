// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_TAB_HELPER_H_
#define HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_TAB_HELPER_H_

#include "content/public/browser/global_routing_id.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

class GURL;

namespace haze::content_blocker {

// Counts the requests blocked on a tab's current page and keeps the Shields
// button in the URL field in step: shown on web pages, with the count.
class ShieldsTabHelper
    : public content::WebContentsObserver,
      public content::WebContentsUserData<ShieldsTabHelper> {
 public:
  ShieldsTabHelper(const ShieldsTabHelper&) = delete;
  ShieldsTabHelper& operator=(const ShieldsTabHelper&) = delete;
  ~ShieldsTabHelper() override;

  // From the blocking proxy of a frame in this tab. Requests of a page that
  // is not shown (prerendering, back/forward cache) do not count.
  static void OnRequestBlocked(content::GlobalRenderFrameHostId frame);

  int blocked_count() const { return blocked_count_; }

  // Whether blocking is on for the shown page, and the switch for its site.
  bool IsBlockingOnForSite() const;
  void SetBlockingOnForSite(bool on);

 private:
  friend class content::WebContentsUserData<ShieldsTabHelper>;

  explicit ShieldsTabHelper(content::WebContents* web_contents);

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;

  void UpdatePageAction();

  int blocked_count_ = 0;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace haze::content_blocker

#endif  // HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_TAB_HELPER_H_
