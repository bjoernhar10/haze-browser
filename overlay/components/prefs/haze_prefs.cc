// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/prefs/haze_prefs.h"

#include "components/pref_registry/pref_registry_syncable.h"
#include "haze/components/default_prefs/default_prefs.h"
#include "haze/components/tracking_params/prefs.h"

namespace haze {

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  tracking_params::RegisterProfilePrefs(registry);
  SetProfilePrefDefaults(registry);
}

}  // namespace haze
