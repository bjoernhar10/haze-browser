// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_TRACKING_PARAMS_URL_CLEANER_H_
#define HAZE_COMPONENTS_TRACKING_PARAMS_URL_CLEANER_H_

#include <optional>
#include <string_view>

class GURL;

namespace haze::tracking_params {

// Whether `name`, already percent-decoded, is on Haze's tracking list
// (tracking_params.list).
bool IsTrackingParameter(std::string_view name);

// Returns `url` without the tracking parameters in its query string, or
// nullopt when there were none to remove. Only http and https URLs are touched,
// and only their query: the fragment and every other part stay as they are,
// and so does each remaining parameter, byte for byte and in order. A query
// left empty is removed together with its "?".
std::optional<GURL> StripTrackingParameters(const GURL& url);

}  // namespace haze::tracking_params

#endif  // HAZE_COMPONENTS_TRACKING_PARAMS_URL_CLEANER_H_
