// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/engine.h"

#include <string_view>
#include <utility>

#include "base/containers/span.h"
#include "base/containers/span_rust.h"
#include "base/memory/ptr_util.h"
#include "base/notreached.h"
#include "haze/components/content_blocker/engine.rs.h"
#include "url/gurl.h"

namespace haze::content_blocker {

namespace {

// adblock-rust's names for the types, from its request.rs.
std::string_view RequestTypeName(ResourceType type) {
  switch (type) {
    case ResourceType::kDocument:
      return "document";
    case ResourceType::kSubdocument:
      return "subdocument";
    case ResourceType::kStylesheet:
      return "stylesheet";
    case ResourceType::kScript:
      return "script";
    case ResourceType::kImage:
      return "image";
    case ResourceType::kFont:
      return "font";
    case ResourceType::kMedia:
      return "media";
    case ResourceType::kObject:
      return "object";
    case ResourceType::kXmlHttpRequest:
      return "xmlhttprequest";
    case ResourceType::kWebSocket:
      return "websocket";
    case ResourceType::kPing:
      return "ping";
    case ResourceType::kOther:
      return "other";
  }
  NOTREACHED();
}

rust::Str ToRustStr(std::string_view text) {
  return rust::Str(text.data(), text.size());
}

}  // namespace

// static
std::unique_ptr<Engine> Engine::Create(
    const std::vector<std::string_view>& lists) {
  rust::Box<internal::FilterSetBuilder> filter_set = internal::new_filter_set();
  for (std::string_view list : lists) {
    filter_set->add_list(base::SpanToRustSlice(base::as_byte_span(list)));
  }
  return base::WrapUnique(
      new Engine(internal::build_engine(std::move(filter_set))));
}

Engine::Engine(rust::Box<internal::Engine> engine)
    : engine_(std::move(engine)) {}

Engine::~Engine() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
}

bool Engine::UseResources(std::string_view resources_json) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return engine_->use_resources(ToRustStr(resources_json));
}

MatchResult Engine::Match(const GURL& url,
                          const GURL& source_url,
                          ResourceType type) const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  MatchResult result;
  if (!url.is_valid()) {
    return result;
  }
  // An invalid source counts as no source: adblock then treats the request
  // as third-party, as it does for one without a document.
  std::string_view source;
  if (source_url.is_valid()) {
    source = source_url.spec();
  }
  internal::MatchResult match = engine_->match_request(
      ToRustStr(url.spec()), ToRustStr(source), ToRustStr(RequestTypeName(type)));
  if (!match.block) {
    return result;
  }
  if (match.redirect.empty()) {
    result.decision = MatchResult::Decision::kBlock;
  } else {
    result.decision = MatchResult::Decision::kRedirect;
    result.redirect_url = std::string(match.redirect);
  }
  return result;
}

}  // namespace haze::content_blocker
