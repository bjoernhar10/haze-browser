// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_BUBBLE_H_
#define HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_BUBBLE_H_

class BrowserWindowInterface;

namespace haze::content_blocker {

// The bubble under the Shields button: how many requests were blocked on the
// active tab's page, the switch for its site, and a link to the settings.
// Plain Chromium dialog parts for now; it gets its own look in the UI steps.
void ShowShieldsBubble(BrowserWindowInterface* browser);

}  // namespace haze::content_blocker

#endif  // HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_BUBBLE_H_
