// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_PREFS_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_PREFS_H_

class PrefRegistrySimple;

// The content blocker's settings live in local state: there is one engine for
// the whole browser, so its lists are the same in every profile.
namespace haze::content_blocker::prefs {

// Off switch for the weekly list updates (docs/PRIVACY.md). Off means the
// bundled snapshot, or the last downloaded copy, stays in use.
inline constexpr char kListUpdatesEnabled[] =
    "haze.content_blocker.list_updates_enabled";
// IDs (filter_lists::kDefaultLists) of default lists the user turned off.
inline constexpr char kDisabledLists[] = "haze.content_blocker.disabled_lists";
// URLs of lists the user added.
inline constexpr char kCustomListUrls[] =
    "haze.content_blocker.custom_list_urls";
// The user's own rules, in filter list syntax.
inline constexpr char kCustomRules[] = "haze.content_blocker.custom_rules";
// When the last update round finished without errors.
inline constexpr char kLastUpdate[] = "haze.content_blocker.last_update";
// Per list URL: {"etag", "last_modified"} of the copy on disk, for
// conditional requests.
inline constexpr char kListValidators[] =
    "haze.content_blocker.list_validators";

void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

}  // namespace haze::content_blocker::prefs

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_PREFS_H_
