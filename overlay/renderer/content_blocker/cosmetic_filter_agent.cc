// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/renderer/content_blocker/cosmetic_filter_agent.h"

#include <string_view>
#include <utility>
#include <vector>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/strings/string_split.h"
#include "content/public/renderer/render_frame.h"
#include "haze/common/haze_features.h"
#include "third_party/blink/public/common/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_css_origin.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_meaningful_layout.h"
#include "url/gurl.h"

namespace haze::content_blocker {

// static
void CosmeticFilterAgent::MaybeCreate(content::RenderFrame* render_frame) {
  if (base::FeatureList::IsEnabled(features::kHazeContentBlocker)) {
    new CosmeticFilterAgent(render_frame);
  }
}

CosmeticFilterAgent::CosmeticFilterAgent(content::RenderFrame* render_frame)
    : content::RenderFrameObserver(render_frame) {}

CosmeticFilterAgent::~CosmeticFilterAgent() = default;

void CosmeticFilterAgent::DidCreateDocumentElement() {
  // A new document: drop what belonged to the last one, including its
  // connection, since the browser end serves one document.
  filters_.reset();
  weak_factory_.InvalidateWeakPtrs();
  wants_generic_ = false;
  layout_before_answer_ = false;
  sent_classes_.clear();
  sent_ids_.clear();

  GURL url(render_frame()->GetWebFrame()->GetDocument().Url());
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  render_frame()->GetBrowserInterfaceBroker().GetInterface(
      filters_.BindNewPipeAndPassReceiver());
  filters_->GetSpecificCss(base::BindOnce(&CosmeticFilterAgent::OnSpecificCss,
                                          weak_factory_.GetWeakPtr()));
}

void CosmeticFilterAgent::OnSpecificCss(const std::string& css,
                                        bool wants_generic) {
  InsertCss(css);
  wants_generic_ = wants_generic;
  if (wants_generic_ && layout_before_answer_) {
    SendNewNames();
  }
}

void CosmeticFilterAgent::DidMeaningfulLayout(
    blink::WebMeaningfulLayout layout_type) {
  if (!filters_.is_bound()) {
    return;
  }
  if (!wants_generic_) {
    // The specific answer has not arrived; it sends the names when it does.
    layout_before_answer_ = true;
    return;
  }
  SendNewNames();
}

void CosmeticFilterAgent::SendNewNames() {
  std::vector<std::string> classes;
  std::vector<std::string> ids;
  blink::WebDocument document = render_frame()->GetWebFrame()->GetDocument();
  for (const blink::WebElement& element :
       document.QuerySelectorAll(blink::WebString("[class],[id]"))) {
    std::string id = element.GetAttribute("id").Utf8();
    if (!id.empty() && sent_ids_.insert(id).second) {
      ids.push_back(std::move(id));
    }
    std::string class_list = element.GetAttribute("class").Utf8();
    for (std::string_view name :
         base::SplitStringPiece(class_list, base::kWhitespaceASCII,
                                base::TRIM_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      if (sent_classes_.emplace(name).second) {
        classes.emplace_back(name);
      }
    }
  }
  if (classes.empty() && ids.empty()) {
    return;
  }
  filters_->GetGenericCss(classes, ids,
                          base::BindOnce(&CosmeticFilterAgent::InsertCss,
                                         weak_factory_.GetWeakPtr()));
}

void CosmeticFilterAgent::InsertCss(const std::string& css) {
  if (css.empty()) {
    return;
  }
  // A user stylesheet: the page's own CSS cannot override it.
  render_frame()->GetWebFrame()->GetDocument().InsertStyleSheet(
      blink::WebString::FromUtf8(css), /*key=*/nullptr,
      blink::WebCssOrigin::kUser);
}

void CosmeticFilterAgent::OnDestruct() {
  delete this;
}

}  // namespace haze::content_blocker
