// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Measures what an engine built from real filter lists costs: build time, heap
// it keeps, and time per match. The numbers go into docs/PROGRESS.md.
//
//   haze_content_blocker_footprint build/src/third_party/haze_filter_lists/*.txt

#include <stdio.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/at_exit.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/process/process_metrics.h"
#include "base/time/time.h"
#include "haze/components/content_blocker/engine.h"
#include "url/gurl.h"

namespace {

using haze::content_blocker::Engine;
using haze::content_blocker::ResourceType;

struct Request {
  const char* url;
  const char* source;
  ResourceType type;
};

// A mix of what a news page loads: trackers, ads, and ordinary resources.
constexpr Request kRequests[] = {
    {"https://www.google-analytics.com/analytics.js", "https://news.example/",
     ResourceType::kScript},
    {"https://securepubads.g.doubleclick.net/tag/js/gpt.js",
     "https://news.example/", ResourceType::kScript},
    {"https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js",
     "https://news.example/", ResourceType::kScript},
    {"https://connect.facebook.net/en_US/fbevents.js", "https://news.example/",
     ResourceType::kScript},
    {"https://bat.bing.com/bat.js", "https://news.example/",
     ResourceType::kScript},
    {"https://static.news.example/app.js", "https://news.example/",
     ResourceType::kScript},
    {"https://static.news.example/style.css", "https://news.example/",
     ResourceType::kStylesheet},
    {"https://images.news.example/photo-1.jpg", "https://news.example/",
     ResourceType::kImage},
    {"https://fonts.news.example/inter.woff2", "https://news.example/",
     ResourceType::kFont},
    {"https://api.news.example/v1/articles?page=2", "https://news.example/",
     ResourceType::kXmlHttpRequest},
    {"https://cdn.jsdelivr.net/npm/lodash@4.17.21/lodash.min.js",
     "https://news.example/", ResourceType::kScript},
    {"https://www.youtube.com/embed/abc", "https://news.example/",
     ResourceType::kSubdocument},
};

size_t HeapInUse() {
  return base::ProcessMetrics::CreateCurrentProcessMetrics()->GetMallocUsage();
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager at_exit;
  base::CommandLine::Init(argc, argv);
  std::vector<std::string> lists;
  size_t list_bytes = 0;
  for (const base::FilePath::StringType& arg :
       base::CommandLine::ForCurrentProcess()->GetArgs()) {
    std::string text;
    if (!base::ReadFileToString(base::FilePath(arg), &text)) {
      fprintf(stderr, "cannot read %s\n", base::FilePath(arg).AsUTF8Unsafe().c_str());
      return 1;
    }
    list_bytes += text.size();
    lists.push_back(std::move(text));
  }
  if (lists.empty()) {
    fprintf(stderr, "usage: %s LIST...\n", argv[0]);
    return 1;
  }
  std::vector<std::string_view> views(lists.begin(), lists.end());

  size_t heap_before = HeapInUse();
  base::TimeTicks start = base::TimeTicks::Now();
  std::unique_ptr<Engine> engine = Engine::Create(views);
  base::TimeDelta build_time = base::TimeTicks::Now() - start;
  // The list text is what the browser loads from the pak and drops once the
  // engine is built; free it to see what the engine itself keeps.
  views.clear();
  lists.clear();
  lists.shrink_to_fit();
  size_t heap_after = HeapInUse();

  constexpr int kRounds = 2000;
  int blocked = 0;
  start = base::TimeTicks::Now();
  for (int round = 0; round < kRounds; ++round) {
    for (const Request& request : kRequests) {
      blocked += engine->Match(GURL(request.url), GURL(request.source),
                               request.type)
                     .decision != haze::content_blocker::MatchResult::
                                      Decision::kAllow;
    }
  }
  base::TimeDelta match_time = base::TimeTicks::Now() - start;
  int matches = kRounds * static_cast<int>(std::size(kRequests));

  printf("lists:          %zu bytes of text in %zu lists\n", list_bytes,
         static_cast<size_t>(argc - 1));
  printf("build:          %.0f ms\n", build_time.InMillisecondsF());
  printf("engine heap:    %.1f MiB\n",
         (static_cast<double>(heap_after) - heap_before) / (1024 * 1024));
  printf("match:          %.2f us per request (%d requests, %d blocked)\n",
         match_time.InMicrosecondsF() / matches, matches, blocked / kRounds);
  return 0;
}
