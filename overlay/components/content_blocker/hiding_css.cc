// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/hiding_css.h"

#include <string_view>

#include "base/strings/string_util.h"

namespace haze::content_blocker {

namespace {

bool IsSafeSelector(std::string_view selector) {
  return !selector.empty() &&
         selector.find_first_of("{}") == std::string_view::npos &&
         selector.find("/*") == std::string_view::npos;
}

}  // namespace

std::string HidingCss(const std::vector<std::string>& selectors) {
  std::string css;
  for (const std::string& selector : selectors) {
    std::string_view trimmed =
        base::TrimWhitespaceASCII(selector, base::TRIM_ALL);
    if (!IsSafeSelector(trimmed)) {
      continue;
    }
    css.append(trimmed);
    css.append(" { display: none !important; }\n");
  }
  return css;
}

}  // namespace haze::content_blocker
