// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_ACTION_H_
#define HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_ACTION_H_

#include <memory>

class BrowserWindowInterface;

namespace actions {
class ActionItem;
}

namespace haze::content_blocker {

// The Shields button's action (kActionHazeShields), which BrowserActions adds
// to the window's actions: opens the Shields bubble for the active tab.
std::unique_ptr<actions::ActionItem> CreateShieldsAction(
    BrowserWindowInterface* browser);

}  // namespace haze::content_blocker

#endif  // HAZE_BROWSER_CONTENT_BLOCKER_SHIELDS_ACTION_H_
