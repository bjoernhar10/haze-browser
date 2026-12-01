// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_ENGINE_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_ENGINE_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/sequence_checker.h"
#include "third_party/rust/cxx/v1/cxx.h"

class GURL;

namespace haze::content_blocker {

namespace internal {
struct Engine;
}  // namespace internal

// What a request loads, as filter rules name it ($script, $image, ...).
enum class ResourceType {
  kDocument,
  kSubdocument,
  kStylesheet,
  kScript,
  kImage,
  kFont,
  kMedia,
  kObject,
  kXmlHttpRequest,
  kWebSocket,
  kPing,
  kOther,
};

struct MatchResult {
  enum class Decision {
    kAllow,
    kBlock,
    // Blocked, and answered with `redirect_url` instead, from a $redirect
    // rule and a resource set with UseResources().
    kRedirect,
  };

  Decision decision = Decision::kAllow;
  // A data: URL, only for kRedirect.
  std::string redirect_url;
};

// Network filtering with adblock-rust on filter lists in Adblock Plus / uBlock
// Origin syntax. Lives on one sequence: matching caches compiled regexes.
class Engine {
 public:
  // Parses `lists`. Lines that are not rules, or rules adblock-rust does not
  // support, are skipped, so this cannot fail.
  static std::unique_ptr<Engine> Create(
      const std::vector<std::string_view>& lists);

  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;
  ~Engine();

  // The resources $redirect rules name (noop.js, 1x1.gif, ...), as the JSON
  // array uBlock Origin's resources compile to. Replaces earlier ones. Returns
  // false and keeps the old set if the JSON does not parse.
  bool UseResources(std::string_view resources_json);

  // `source_url` is the document the request comes from; it decides whether
  // the request is third-party and which $domain rules apply. Invalid URLs are
  // allowed: there is nothing to match them against.
  MatchResult Match(const GURL& url,
                    const GURL& source_url,
                    ResourceType type) const;

 private:
  explicit Engine(rust::Box<internal::Engine> engine);

  rust::Box<internal::Engine> engine_;
  SEQUENCE_CHECKER(sequence_checker_);
};

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_ENGINE_H_
