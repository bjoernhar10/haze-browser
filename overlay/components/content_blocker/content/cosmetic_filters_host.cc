// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/content/cosmetic_filters_host.h"

#include <utility>

#include "base/functional/bind.h"
#include "content/public/browser/render_frame_host.h"
#include "haze/components/content_blocker/engine.h"
#include "haze/components/content_blocker/hiding_css.h"
#include "haze/components/content_blocker/shared_engine.h"
#include "url/gurl.h"

namespace haze::content_blocker {

namespace {

// Bounds what a renderer can make the engine work on.
std::vector<std::string> Bounded(const std::vector<std::string>& names) {
  std::vector<std::string> bounded;
  for (const std::string& name : names) {
    if (bounded.size() == CosmeticFiltersHost::kMaxNamesPerBatch) {
      break;
    }
    if (!name.empty() && name.size() <= CosmeticFiltersHost::kMaxNameLength) {
      bounded.push_back(name);
    }
  }
  return bounded;
}

}  // namespace

// static
void CosmeticFiltersHost::Create(
    content::RenderFrameHost* frame,
    mojo::PendingReceiver<mojom::CosmeticFilters> receiver,
    const SharedEngine& engine,
    IsBlockingOnCallback is_blocking_on) {
  base::MakeSelfDeleting<CosmeticFiltersHost>(
      *frame, std::move(receiver), engine, std::move(is_blocking_on));
}

CosmeticFiltersHost::CosmeticFiltersHost(
    content::RenderFrameHost& frame,
    mojo::PendingReceiver<mojom::CosmeticFilters> receiver,
    const SharedEngine& engine,
    IsBlockingOnCallback is_blocking_on,
    base::SelfDeletingPassKey key)
    : DocumentService(frame, std::move(receiver), key),
      engine_(engine),
      is_blocking_on_(std::move(is_blocking_on)) {}

CosmeticFiltersHost::~CosmeticFiltersHost() = default;

bool CosmeticFiltersHost::IsBlockingOn() const {
  return is_blocking_on_.Run(
      render_frame_host().GetOutermostMainFrame()->GetLastCommittedURL());
}

void CosmeticFiltersHost::GetSpecificCss(GetSpecificCssCallback callback) {
  if (!IsBlockingOn()) {
    std::move(callback).Run(std::string(), /*wants_generic=*/false);
    return;
  }
  engine_->GetCosmeticResources(
      render_frame_host().GetLastCommittedURL(),
      base::BindOnce(&CosmeticFiltersHost::OnCosmeticResources,
                     weak_factory_.GetWeakPtr(), std::move(callback)));
}

void CosmeticFiltersHost::OnCosmeticResources(GetSpecificCssCallback callback,
                                              CosmeticResources resources) {
  wants_generic_ = !resources.generichide;
  exceptions_ = std::move(resources.exceptions);
  std::move(callback).Run(HidingCss(resources.hide_selectors), wants_generic_);
}

void CosmeticFiltersHost::GetGenericCss(const std::vector<std::string>& classes,
                                        const std::vector<std::string>& ids,
                                        GetGenericCssCallback callback) {
  // Generic batches only make sense after the specific answer said so.
  if (!wants_generic_ || !IsBlockingOn()) {
    std::move(callback).Run(std::string());
    return;
  }
  engine_->GetHiddenClassIdSelectors(
      Bounded(classes), Bounded(ids), exceptions_,
      base::BindOnce(
          [](GetGenericCssCallback callback,
             std::vector<std::string> selectors) {
            std::move(callback).Run(HidingCss(selectors));
          },
          std::move(callback)));
}

}  // namespace haze::content_blocker
