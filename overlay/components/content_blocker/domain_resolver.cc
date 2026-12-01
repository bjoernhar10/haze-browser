// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/domain_resolver.h"

#include <string>
#include <string_view>

#include "net/base/registry_controlled_domains/registry_controlled_domain.h"

namespace haze::content_blocker::internal {

namespace rcd = net::registry_controlled_domains;

namespace {

std::string_view ToStringView(rust::Str text) {
  return std::string_view(text.data(), text.size());
}

}  // namespace

// Private registries (github.io, ...) count, as in adblock's embedded list:
// a rule for one user's site must not cover all of them.
size_t RegistrableDomainLength(rust::Str host) {
  std::string_view host_view = ToStringView(host);
  std::string domain =
      rcd::GetDomainAndRegistry(host_view, rcd::INCLUDE_PRIVATE_REGISTRIES);
  // adblock passes lowercase ASCII hosts, so the canonical domain is a suffix
  // of the input; anything else is treated as having no domain.
  if (domain.empty() || !host_view.ends_with(domain)) {
    return 0;
  }
  return domain.size();
}

bool IsPublicSuffix(rust::Str domain) {
  return rcd::HostIsRegistryIdentifier(ToStringView(domain),
                                       rcd::INCLUDE_PRIVATE_REGISTRIES);
}

}  // namespace haze::content_blocker::internal
