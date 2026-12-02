// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_CONTENT_COSMETIC_FILTERS_HOST_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_CONTENT_COSMETIC_FILTERS_HOST_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "content/public/browser/document_service.h"
#include "haze/components/content_blocker/mojom/cosmetic_filters.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"

class GURL;

namespace haze::content_blocker {

class SharedEngine;
struct CosmeticResources;

// The browser end of element hiding for one document: answers with CSS built
// from the shared engine for the document's committed URL.
class CosmeticFiltersHost
    : public content::DocumentService<mojom::CosmeticFilters> {
 public:
  // Whether blocking applies on the page `top_frame_url`; false when the user
  // made an exception for the site.
  using IsBlockingOnCallback =
      base::RepeatingCallback<bool(const GURL& top_frame_url)>;

  // The renderer sends class and id names in batches; anything beyond these
  // limits is dropped rather than matched.
  static constexpr size_t kMaxNamesPerBatch = 4096;
  static constexpr size_t kMaxNameLength = 256;

  // `engine` must outlive every document.
  static void Create(content::RenderFrameHost* frame,
                     mojo::PendingReceiver<mojom::CosmeticFilters> receiver,
                     const SharedEngine& engine,
                     IsBlockingOnCallback is_blocking_on);

  CosmeticFiltersHost(content::RenderFrameHost& frame,
                      mojo::PendingReceiver<mojom::CosmeticFilters> receiver,
                      const SharedEngine& engine,
                      IsBlockingOnCallback is_blocking_on,
                      base::SelfDeletingPassKey key);
  CosmeticFiltersHost(const CosmeticFiltersHost&) = delete;
  CosmeticFiltersHost& operator=(const CosmeticFiltersHost&) = delete;
  ~CosmeticFiltersHost() override;

  // mojom::CosmeticFilters:
  void GetSpecificCss(GetSpecificCssCallback callback) override;
  void GetGenericCss(const std::vector<std::string>& classes,
                     const std::vector<std::string>& ids,
                     GetGenericCssCallback callback) override;

 private:
  bool IsBlockingOn() const;
  void OnCosmeticResources(GetSpecificCssCallback callback,
                           CosmeticResources resources);

  const raw_ref<const SharedEngine> engine_;
  IsBlockingOnCallback is_blocking_on_;
  // From the page's resources, for the generic batches that follow.
  bool wants_generic_ = false;
  std::vector<std::string> exceptions_;

  base::WeakPtrFactory<CosmeticFiltersHost> weak_factory_{this};
};

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_CONTENT_COSMETIC_FILTERS_HOST_H_
