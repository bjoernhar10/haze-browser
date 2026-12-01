// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/prefs.h"

#include "base/time/time.h"
#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"

namespace haze::content_blocker::prefs {

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kListUpdatesEnabled, true);
  registry->RegisterListPref(kDisabledLists);
  registry->RegisterListPref(kCustomListUrls);
  registry->RegisterStringPref(kCustomRules, "");
  registry->RegisterTimePref(kLastUpdate, base::Time());
  registry->RegisterDictionaryPref(kListValidators);
}

}  // namespace haze::content_blocker::prefs
