// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/content/blocking_url_loader_factory.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "haze/components/content_blocker/shared_engine.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "net/base/net_errors.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/early_hints.mojom.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"

namespace haze::content_blocker {

namespace {

using network::mojom::RequestDestination;

bool IsHttpOrWs(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() || url.SchemeIsWSOrWSS();
}

}  // namespace

ResourceType ResourceTypeForRequest(const network::ResourceRequest& request) {
  switch (request.destination) {
    case RequestDestination::kDocument:
      return ResourceType::kDocument;
    case RequestDestination::kFrame:
    case RequestDestination::kIframe:
    case RequestDestination::kFencedframe:
      return ResourceType::kSubdocument;
    // Worker scripts are scripts to filter lists ($script covers them).
    case RequestDestination::kScript:
    case RequestDestination::kWorker:
    case RequestDestination::kSharedWorker:
    case RequestDestination::kServiceWorker:
    case RequestDestination::kAudioWorklet:
    case RequestDestination::kPaintWorklet:
      return ResourceType::kScript;
    case RequestDestination::kStyle:
      return ResourceType::kStylesheet;
    case RequestDestination::kImage:
      return ResourceType::kImage;
    case RequestDestination::kFont:
      return ResourceType::kFont;
    case RequestDestination::kAudio:
    case RequestDestination::kVideo:
    case RequestDestination::kTrack:
      return ResourceType::kMedia;
    case RequestDestination::kObject:
    case RequestDestination::kEmbed:
      return ResourceType::kObject;
    // fetch() and XMLHttpRequest; keepalive ones are sendBeacon() and
    // fetch(keepalive), which lists call $ping.
    case RequestDestination::kEmpty:
      return request.keepalive ? ResourceType::kPing
                               : ResourceType::kXmlHttpRequest;
    default:
      return ResourceType::kOther;
  }
}

// Stands between one request's client and its loader for as long as the
// request may still be redirected, and blocks it at the start or at any
// redirect.
class BlockingURLLoaderFactory::InProgressRequest
    : public network::mojom::URLLoader,
      public network::mojom::URLLoaderClient {
 public:
  InProgressRequest(
      BlockingURLLoaderFactory& factory,
      mojo::PendingReceiver<network::mojom::URLLoader> loader_receiver,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& traffic_annotation)
      : factory_(factory),
        request_id_(request_id),
        options_(options),
        request_(request),
        traffic_annotation_(traffic_annotation),
        type_(ResourceTypeForRequest(request)),
        target_client_(std::move(client)),
        loader_receiver_(this, std::move(loader_receiver)) {
    target_client_.set_disconnect_handler(base::BindOnce(
        &InProgressRequest::Finish, base::Unretained(this)));
    loader_receiver_.set_disconnect_handler(base::BindOnce(
        &InProgressRequest::Finish, base::Unretained(this)));
  }

  InProgressRequest(const InProgressRequest&) = delete;
  InProgressRequest& operator=(const InProgressRequest&) = delete;
  ~InProgressRequest() override = default;

  void Start() {
    factory_->engine_->Match(
        request_.url, factory_->SourceUrlFor(request_), type_,
        base::BindOnce(&InProgressRequest::OnStartChecked,
                       weak_factory_.GetWeakPtr()));
  }

  // network::mojom::URLLoader:
  void FollowRedirect(
      network::HttpRequestHeadersUpdateParams headers_update_params,
      const std::optional<GURL>& new_url) override {
    target_loader_->FollowRedirect(std::move(headers_update_params), new_url);
  }

  void SetPriority(net::RequestPriority priority,
                   int32_t intra_priority_value) override {
    if (target_loader_) {
      target_loader_->SetPriority(priority, intra_priority_value);
      return;
    }
    request_.priority = priority;
    request_.priority_incremental = intra_priority_value;
  }

  // network::mojom::URLLoaderClient:
  void OnReceiveEarlyHints(network::mojom::EarlyHintsPtr early_hints) override {
    target_client_->OnReceiveEarlyHints(std::move(early_hints));
  }

  void OnReceiveResponse(
      network::mojom::URLResponseHeadPtr head,
      mojo::ScopedDataPipeConsumerHandle body,
      std::optional<mojo_base::BigBuffer> cached_metadata) override {
    target_client_->OnReceiveResponse(std::move(head), std::move(body),
                                      std::move(cached_metadata));
  }

  void OnReceiveRedirect(const net::RedirectInfo& redirect_info,
                         network::mojom::URLResponseHeadPtr head) override {
    // The loader waits for FollowRedirect(), so nothing else arrives while
    // the new URL is checked.
    network::ResourceRequest redirected = request_;
    redirected.url = redirect_info.new_url;
    factory_->engine_->Match(
        redirect_info.new_url, factory_->SourceUrlFor(redirected), type_,
        base::BindOnce(&InProgressRequest::OnRedirectChecked,
                       weak_factory_.GetWeakPtr(), redirect_info,
                       std::move(head)));
  }

  void OnUploadProgress(int64_t current_position,
                        int64_t total_size,
                        OnUploadProgressCallback callback) override {
    target_client_->OnUploadProgress(current_position, total_size,
                                     std::move(callback));
  }

  void OnTransferSizeUpdated(int32_t transfer_size_diff) override {
    target_client_->OnTransferSizeUpdated(transfer_size_diff);
  }

  // The last message of a load; the pipes close behind it.
  void OnComplete(const network::URLLoaderCompletionStatus& status) override {
    target_client_->OnComplete(status);
    Finish();
  }

 private:
  void OnStartChecked(MatchResult result) {
    if (result.decision != MatchResult::Decision::kAllow) {
      Block();
      return;
    }
    // The request goes out as the client sent it; only the reply pipe passes
    // through here, so redirects can be checked too.
    factory_->target_factory_->CreateLoaderAndStart(
        target_loader_.BindNewPipeAndPassReceiver(), request_id_, options_,
        request_, client_receiver_.BindNewPipeAndPassRemote(),
        traffic_annotation_);
    client_receiver_.set_disconnect_handler(base::BindOnce(
        &InProgressRequest::OnLoaderGone, base::Unretained(this)));
  }

  void OnRedirectChecked(const net::RedirectInfo& redirect_info,
                         network::mojom::URLResponseHeadPtr head,
                         MatchResult result) {
    if (result.decision != MatchResult::Decision::kAllow) {
      Block();
      return;
    }
    request_.url = redirect_info.new_url;
    target_client_->OnReceiveRedirect(redirect_info, std::move(head));
  }

  void Block() {
    if (factory_->context_.on_blocked) {
      factory_->context_.on_blocked.Run();
    }
    target_client_->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
    Finish();
  }

  // The network side closed without OnComplete(), e.g. the network service
  // crashed: the client must not wait forever.
  void OnLoaderGone() {
    target_client_->OnComplete(
        network::URLLoaderCompletionStatus(net::ERR_ABORTED));
    Finish();
  }

  // Destroys `this`.
  void Finish() { factory_->RemoveRequest(this); }

  const raw_ref<BlockingURLLoaderFactory> factory_;
  const int32_t request_id_;
  const uint32_t options_;
  network::ResourceRequest request_;
  const net::MutableNetworkTrafficAnnotationTag traffic_annotation_;
  const ResourceType type_;

  // Messages from the network side go to the client, and the client's to the
  // network side.
  mojo::Remote<network::mojom::URLLoaderClient> target_client_;
  mojo::Receiver<network::mojom::URLLoaderClient> client_receiver_{this};
  mojo::Receiver<network::mojom::URLLoader> loader_receiver_;
  mojo::Remote<network::mojom::URLLoader> target_loader_;

  base::WeakPtrFactory<InProgressRequest> weak_factory_{this};
};

BlockingURLLoaderFactory::Context::Context() = default;
BlockingURLLoaderFactory::Context::Context(const Context&) = default;
BlockingURLLoaderFactory::Context& BlockingURLLoaderFactory::Context::operator=(
    const Context&) = default;
BlockingURLLoaderFactory::Context::~Context() = default;

// static
void BlockingURLLoaderFactory::Install(
    const SharedEngine& engine,
    IsBlockingOnCallback is_blocking_on,
    Context context,
    network::URLLoaderFactoryBuilder& factory_builder) {
  auto [receiver, remote] = factory_builder.Append();
  // Owns itself; see DeleteIfUnused().
  new BlockingURLLoaderFactory(std::move(receiver), std::move(remote), engine,
                               std::move(is_blocking_on), std::move(context));
}

BlockingURLLoaderFactory::BlockingURLLoaderFactory(
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
    mojo::PendingRemote<network::mojom::URLLoaderFactory> target,
    const SharedEngine& engine,
    IsBlockingOnCallback is_blocking_on,
    Context context)
    : target_factory_(std::move(target)),
      engine_(engine),
      is_blocking_on_(std::move(is_blocking_on)),
      context_(std::move(context)) {
  receivers_.Add(this, std::move(receiver));
  receivers_.set_disconnect_handler(base::BindRepeating(
      &BlockingURLLoaderFactory::DeleteIfUnused, base::Unretained(this)));
  target_factory_.set_disconnect_handler(
      base::BindOnce(&BlockingURLLoaderFactory::OnTargetFactoryDisconnect,
                     base::Unretained(this)));
}

BlockingURLLoaderFactory::~BlockingURLLoaderFactory() = default;

void BlockingURLLoaderFactory::CreateLoaderAndStart(
    mojo::PendingReceiver<network::mojom::URLLoader> loader_receiver,
    int32_t request_id,
    uint32_t options,
    const network::ResourceRequest& request,
    mojo::PendingRemote<network::mojom::URLLoaderClient> client,
    const net::MutableNetworkTrafficAnnotationTag& traffic_annotation) {
  // Filter lists only describe web requests, and an exception for the page
  // means this request is none of Haze's business: both go straight on,
  // without a hop through here for their replies.
  // A top-level navigation is the user's own choice of page; only what pages
  // load is filtered.
  std::optional<GURL> top_frame_url = TopFrameUrlFor(request);
  if (!IsHttpOrWs(request.url) ||
      request.destination == RequestDestination::kDocument ||
      (top_frame_url && !is_blocking_on_.Run(*top_frame_url))) {
    target_factory_->CreateLoaderAndStart(std::move(loader_receiver),
                                          request_id, options, request,
                                          std::move(client), traffic_annotation);
    return;
  }
  auto in_progress = std::make_unique<InProgressRequest>(
      *this, std::move(loader_receiver), request_id, options, request,
      std::move(client), traffic_annotation);
  InProgressRequest* raw = in_progress.get();
  requests_.insert(std::move(in_progress));
  raw->Start();
}

void BlockingURLLoaderFactory::Clone(
    mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver) {
  receivers_.Add(this, std::move(receiver));
}

GURL BlockingURLLoaderFactory::SourceUrlFor(
    const network::ResourceRequest& request) const {
  if (!context_.initiator.opaque()) {
    return context_.initiator.GetURL();
  }
  // Navigation factories have no initiator of their own; a frame's
  // navigation comes from its parent.
  if (request.request_initiator && !request.request_initiator->opaque()) {
    return request.request_initiator->GetURL();
  }
  return GURL();
}

std::optional<GURL> BlockingURLLoaderFactory::TopFrameUrlFor(
    const network::ResourceRequest& request) const {
  if (request.destination == RequestDestination::kDocument) {
    return request.url;
  }
  if (request.trusted_params) {
    const std::optional<url::Origin>& top =
        request.trusted_params->isolation_info.top_frame_origin();
    if (top && !top->opaque()) {
      return top->GetURL();
    }
  }
  if (context_.top_frame_origin && !context_.top_frame_origin->opaque()) {
    return context_.top_frame_origin->GetURL();
  }
  return std::nullopt;
}

void BlockingURLLoaderFactory::RemoveRequest(InProgressRequest* request) {
  auto it = requests_.find(request);
  CHECK(it != requests_.end());
  requests_.erase(it);
  DeleteIfUnused();
}

// Requests already started keep their own pipes to the network side, so they
// finish; only new ones would have nowhere to go.
void BlockingURLLoaderFactory::OnTargetFactoryDisconnect() {
  receivers_.Clear();
  DeleteIfUnused();
}

void BlockingURLLoaderFactory::DeleteIfUnused() {
  if (receivers_.empty() && requests_.empty()) {
    delete this;
  }
}

}  // namespace haze::content_blocker
