// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_RENDERER_CONTENT_BLOCKER_COSMETIC_FILTER_AGENT_H_
#define HAZE_RENDERER_CONTENT_BLOCKER_COSMETIC_FILTER_AGENT_H_

#include <set>
#include <string>

#include "base/memory/weak_ptr.h"
#include "content/public/renderer/render_frame_observer.h"
#include "haze/components/content_blocker/mojom/cosmetic_filters.mojom.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace haze::content_blocker {

// Element hiding in one frame. At document start it asks the browser for the
// page's own hiding CSS and injects it as a user stylesheet. Generic rules
// need the page's class and id names, so those go to the browser in batches
// only once the page has painted something, and again when parsing and
// loading finish: first paint never waits for them.
class CosmeticFilterAgent : public content::RenderFrameObserver {
 public:
  // From ChromeContentRendererClient::RenderFrameCreated(). Owns itself.
  static void MaybeCreate(content::RenderFrame* render_frame);

  CosmeticFilterAgent(const CosmeticFilterAgent&) = delete;
  CosmeticFilterAgent& operator=(const CosmeticFilterAgent&) = delete;

 private:
  explicit CosmeticFilterAgent(content::RenderFrame* render_frame);
  ~CosmeticFilterAgent() override;

  // content::RenderFrameObserver:
  void DidCreateDocumentElement() override;
  void DidMeaningfulLayout(blink::WebMeaningfulLayout layout_type) override;
  void OnDestruct() override;

  void OnSpecificCss(const std::string& css, bool wants_generic);
  // Sends the class and id names not sent for this document yet.
  void SendNewNames();
  void InsertCss(const std::string& css);

  mojo::Remote<mojom::CosmeticFilters> filters_;
  // Per document.
  bool wants_generic_ = false;
  bool layout_before_answer_ = false;
  std::set<std::string> sent_classes_;
  std::set<std::string> sent_ids_;

  base::WeakPtrFactory<CosmeticFilterAgent> weak_factory_{this};
};

}  // namespace haze::content_blocker

#endif  // HAZE_RENDERER_CONTENT_BLOCKER_COSMETIC_FILTER_AGENT_H_
