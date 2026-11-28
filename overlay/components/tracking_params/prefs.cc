// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/tracking_params/prefs.h"

#include "components/prefs/pref_registry_simple.h"

namespace haze::tracking_params {

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kStripEnabledPref, true);
}

}  // namespace haze::tracking_params
