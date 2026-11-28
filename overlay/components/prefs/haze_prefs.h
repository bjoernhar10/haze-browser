// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_PREFS_HAZE_PREFS_H_
#define HAZE_COMPONENTS_PREFS_HAZE_PREFS_H_

namespace user_prefs {
class PrefRegistrySyncable;
}  // namespace user_prefs

namespace haze {

// The one call Chromium makes into Haze while registering profile prefs, at
// the end of chrome::RegisterProfilePrefs: registers Haze's own prefs, then
// changes the defaults of Chromium's (default_prefs/).
void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

}  // namespace haze

#endif  // HAZE_COMPONENTS_PREFS_HAZE_PREFS_H_
