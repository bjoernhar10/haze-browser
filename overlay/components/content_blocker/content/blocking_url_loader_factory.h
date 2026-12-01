// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_COMPONENTS_CONTENT_BLOCKER_CONTENT_BLOCKING_URL_LOADER_FACTORY_H_
#define HAZE_COMPONENTS_CONTENT_BLOCKER_CONTENT_BLOCKING_URL_LOADER_FACTORY_H_

#include <memory>
#include <optional>
#include <set>

#include "base/containers/unique_ptr_adapters.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "haze/components/content_blocker/engine.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace network {
class URLLoaderFactoryBuilder;
}

namespace haze::content_blocker {

class SharedEngine;

// The filter type a request has in list syntax, from its fetch destination.
ResourceType ResourceTypeForRequest(const network::ResourceRequest& request);

// Sits in front of a URLLoaderFactory and fails every request, and every
// redirect, that the shared engine blocks with net::ERR_BLOCKED_BY_CLIENT, as
// Chromium does for requests extensions block. Requests that pass go on
// unchanged. Lives on the UI thread, where it was created, and deletes itself
// once nobody holds it and its last request is done: a navigation drops its
// factory right after starting the one request it makes.
class BlockingURLLoaderFactory : public network::mojom::URLLoaderFactory {
 public:
  // Whether blocking applies on the page `top_frame_url`; false when the user
  // has made an exception for the site. Asked once per request, on the UI
  // thread.
  using IsBlockingOnCallback =
      base::RepeatingCallback<bool(const GURL& top_frame_url)>;

  // What the factory knows about where its requests come from. The values
  // come from the browser, not the renderer, and take precedence over what a
  // request says about itself.
  struct Context {
    Context();
    Context(const Context&);
    Context& operator=(const Context&);
    ~Context();

    // The document or worker the factory is for; opaque for navigations.
    url::Origin initiator;
    // The top-level page, when the factory is for one page.
    std::optional<url::Origin> top_frame_origin;
    // Runs on the UI thread for each request it blocks, for the count the
    // Shields button shows. May be null.
    base::RepeatingClosure on_blocked;
  };

  // Adds the factory to `factory_builder`. `engine` must outlive it.
  static void Install(const SharedEngine& engine,
                      IsBlockingOnCallback is_blocking_on,
                      Context context,
                      network::URLLoaderFactoryBuilder& factory_builder);

  BlockingURLLoaderFactory(const BlockingURLLoaderFactory&) = delete;
  BlockingURLLoaderFactory& operator=(const BlockingURLLoaderFactory&) =
      delete;

  // network::mojom::URLLoaderFactory:
  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader_receiver,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& traffic_annotation)
      override;
  void Clone(mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver)
      override;

 private:
  class InProgressRequest;

  BlockingURLLoaderFactory(
      mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
      mojo::PendingRemote<network::mojom::URLLoaderFactory> target,
      const SharedEngine& engine,
      IsBlockingOnCallback is_blocking_on,
      Context context);
  ~BlockingURLLoaderFactory() override;

  // The document a request is matched for: whoever made it.
  GURL SourceUrlFor(const network::ResourceRequest& request) const;
  // The page whose exception, if any, applies.
  std::optional<GURL> TopFrameUrlFor(
      const network::ResourceRequest& request) const;

  void RemoveRequest(InProgressRequest* request);
  void OnTargetFactoryDisconnect();
  void DeleteIfUnused();

  mojo::ReceiverSet<network::mojom::URLLoaderFactory> receivers_;
  mojo::Remote<network::mojom::URLLoaderFactory> target_factory_;
  const raw_ref<const SharedEngine> engine_;
  IsBlockingOnCallback is_blocking_on_;
  Context context_;
  std::set<std::unique_ptr<InProgressRequest>, base::UniquePtrComparator>
      requests_;
};

}  // namespace haze::content_blocker

#endif  // HAZE_COMPONENTS_CONTENT_BLOCKER_CONTENT_BLOCKING_URL_LOADER_FACTORY_H_
