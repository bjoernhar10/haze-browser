// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_DOMAIN_RESOLVER_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_DOMAIN_RESOLVER_H_

#include <stddef.h>

#include "third_party/rust/cxx/v1/cxx.h"

// Called from engine.rs: adblock-rust asks these for registrable domains, so it
// uses Chromium's Public Suffix List instead of embedding its own.
namespace haze::content_blocker::internal {

// The length of `host`'s registrable domain (eTLD+1), which is a suffix of
// `host`, or 0 when it has none (an IP address, a bare public suffix).
size_t RegistrableDomainLength(rust::Str host);

// Whether `domain` is only a public suffix, like "co.uk", and so too broad for
// a domain-specific rule.
bool IsPublicSuffix(rust::Str domain);

}  // namespace haze::content_blocker::internal

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_DOMAIN_RESOLVER_H_
