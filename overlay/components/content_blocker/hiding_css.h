// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_HIDING_CSS_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_HIDING_CSS_H_

#include <string>
#include <vector>

namespace haze::content_blocker {

// A user stylesheet that hides what `selectors` match. Each selector gets a
// rule of its own: one invalid selector in a list would drop the whole rule.
// Selectors that could end the rule or open a comment ('{', '}', "/*") are
// left out, so a list can only ever hide elements.
std::string HidingCss(const std::vector<std::string>& selectors);

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_HIDING_CSS_H_
