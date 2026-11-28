// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/tracking_params/url_cleaner.h"

#include <algorithm>
#include <string>
#include <vector>

#include "base/strings/escape.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "haze/components/tracking_params/tracking_params_data.h"
#include "url/gurl.h"

namespace haze::tracking_params {

namespace {

// The parameter's name: everything before the first "=", or all of it for a
// bare "fbclid". Decoded, so "utm%5Fsource" is recognised as utm_source; an
// encoded "=" or "&" stays part of the name, as it does for the server.
std::string DecodedName(std::string_view parameter) {
  return base::UnescapeBinaryURLComponent(
      parameter.substr(0, parameter.find('=')), base::UnescapeRule::NORMAL);
}

}  // namespace

bool IsTrackingParameter(std::string_view name) {
  if (std::ranges::binary_search(data::kExactNames, name)) {
    return true;
  }
  return std::ranges::any_of(data::kPrefixes, [name](std::string_view prefix) {
    // "utm_" itself names nothing; "utm_source" does.
    return name.size() > prefix.size() && name.starts_with(prefix);
  });
}

std::optional<GURL> StripTrackingParameters(const GURL& url) {
  if (!url.SchemeIsHTTPOrHTTPS() || !url.has_query()) {
    return std::nullopt;
  }

  // Split on "&" only, keeping empty pieces: rejoining what is left must give
  // back exactly the original bytes of every parameter that stays.
  std::vector<std::string_view> kept;
  bool removed = false;
  for (std::string_view parameter : base::SplitStringPiece(
           url.query(), "&", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL)) {
    if (!parameter.empty() && IsTrackingParameter(DecodedName(parameter))) {
      removed = true;
    } else {
      kept.push_back(parameter);
    }
  }
  if (!removed) {
    return std::nullopt;
  }

  // Only "&"s between removed parameters are left: nothing worth keeping.
  const bool nothing_left = std::ranges::all_of(
      kept, [](std::string_view parameter) { return parameter.empty(); });
  const std::string query = base::JoinString(kept, "&");
  GURL::Replacements replacements;
  if (nothing_left) {
    replacements.ClearQuery();
  } else {
    replacements.SetQueryStr(query);
  }
  return url.ReplaceComponents(replacements);
}

}  // namespace haze::tracking_params
