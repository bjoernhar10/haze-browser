// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/content_blocker/content_blocker_hooks.h"

#include <utility>
#include <vector>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "haze/browser/content_blocker/content_blocker_service.h"
#include "haze/browser/content_blocker/shields_tab_helper.h"
#include "haze/common/haze_features.h"
#include "haze/components/content_blocker/content/blocking_url_loader_factory.h"
#include "haze/components/content_blocker/content/cosmetic_filters_host.h"
#include "haze/components/content_blocker/mojom/cosmetic_filters.mojom.h"
#include "haze/components/content_blocker/shared_engine.h"
#include "net/base/isolation_info.h"
#include "net/http/http_request_headers.h"
#include "services/network/public/mojom/websocket.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace haze::content_blocker {

namespace {

using URLLoaderFactoryType =
    content::ContentBrowserClient::URLLoaderFactoryType;

// The content setting is an exception list: ALLOW means the user lets the
// site load what the lists block.
bool IsBlockingOn(scoped_refptr<HostContentSettingsMap> settings,
                  const GURL& top_frame_url) {
  return settings->GetContentSetting(
             top_frame_url, top_frame_url,
             ContentSettingsType::HAZE_CONTENT_BLOCKER) != CONTENT_SETTING_ALLOW;
}

HostContentSettingsMap* SettingsFor(content::BrowserContext* browser_context) {
  return HostContentSettingsMapFactory::GetForProfile(
      Profile::FromBrowserContext(browser_context));
}

bool ProxiesType(URLLoaderFactoryType type) {
  switch (type) {
    case URLLoaderFactoryType::kNavigation:
    case URLLoaderFactoryType::kDocumentSubResource:
    case URLLoaderFactoryType::kWorkerMainResource:
    case URLLoaderFactoryType::kWorkerSubResource:
    case URLLoaderFactoryType::kServiceWorkerScript:
    case URLLoaderFactoryType::kServiceWorkerSubResource:
    case URLLoaderFactoryType::kPrefetch:
    case URLLoaderFactoryType::kEarlyHints:
      return true;
    // Downloads and DevTools are the user's own requests.
    case URLLoaderFactoryType::kDownload:
    case URLLoaderFactoryType::kDevTools:
      return false;
  }
}

void ConnectIfAllowed(content::GlobalRenderFrameHostId frame,
                      content::ContentBrowserClient::WebSocketFactory factory,
                      const GURL& url,
                      std::vector<network::mojom::HttpHeaderPtr> headers,
                      mojo::PendingRemote<network::mojom::WebSocketHandshakeClient>
                          handshake_client,
                      mojo::PendingRemote<
                          network::mojom::WebSocketAuthenticationHandler>
                          auth_handler,
                      mojo::PendingRemote<network::mojom::TrustedHeaderClient>
                          header_client,
                      MatchResult result) {
  // Dropping the handshake client fails the connection in the page, as a
  // network error would.
  if (result.decision != MatchResult::Decision::kAllow) {
    ShieldsTabHelper::OnRequestBlocked(frame);
    return;
  }
  std::move(factory).Run(url, std::move(headers), std::move(handshake_client),
                         std::move(auth_handler), std::move(header_client));
}

}  // namespace

const SharedEngine& GetSharedEngine() {
  return ContentBlockerService::Get().engine();
}

void SetListsForTesting(std::vector<std::string> lists) {
  ContentBlockerService::Get().SetListsForTesting(std::move(lists));
}

void MaybeProxyURLLoaderFactory(
    content::BrowserContext* browser_context,
    content::RenderFrameHost* frame,
    URLLoaderFactoryType type,
    const url::Origin& request_initiator,
    const net::IsolationInfo& isolation_info,
    network::URLLoaderFactoryBuilder& factory_builder) {
  if (!base::FeatureList::IsEnabled(features::kHazeContentBlocker) ||
      !ProxiesType(type)) {
    return;
  }
  BlockingURLLoaderFactory::Context context;
  context.initiator = request_initiator;
  context.top_frame_origin = isolation_info.top_frame_origin();
  // Requests of a frame count towards its tab's Shields button. The helper
  // must exist before the page commits, to show the button on it.
  if (frame) {
    ShieldsTabHelper::CreateForWebContents(
        content::WebContents::FromRenderFrameHost(frame));
    context.on_blocked = base::BindRepeating(
        &ShieldsTabHelper::OnRequestBlocked, frame->GetGlobalId());
  }
  BlockingURLLoaderFactory::Install(
      GetSharedEngine(),
      base::BindRepeating(&IsBlockingOn,
                          base::WrapRefCounted(SettingsFor(browser_context))),
      std::move(context), factory_builder);
}

bool WillInterceptWebSocket(content::RenderFrameHost* frame) {
  return frame && base::FeatureList::IsEnabled(features::kHazeContentBlocker);
}

content::ContentBrowserClient::WebSocketFactory WrapWebSocketFactory(
    content::RenderFrameHost* frame,
    const GURL& url,
    content::ContentBrowserClient::WebSocketFactory factory) {
  if (!WillInterceptWebSocket(frame)) {
    return factory;
  }
  GURL top_frame_url = frame->GetOutermostMainFrame()->GetLastCommittedURL();
  if (!IsBlockingOn(base::WrapRefCounted(
                        SettingsFor(frame->GetBrowserContext())),
                    top_frame_url)) {
    return factory;
  }
  GURL source_url = frame->GetLastCommittedOrigin().GetURL();
  return base::BindOnce(
      [](content::GlobalRenderFrameHostId frame_id, GURL source_url,
         content::ContentBrowserClient::WebSocketFactory factory,
         const GURL& url, std::vector<network::mojom::HttpHeaderPtr> headers,
         mojo::PendingRemote<network::mojom::WebSocketHandshakeClient>
             handshake_client,
         mojo::PendingRemote<network::mojom::WebSocketAuthenticationHandler>
             auth_handler,
         mojo::PendingRemote<network::mojom::TrustedHeaderClient>
             header_client) {
        GetSharedEngine().Match(
            url, source_url, ResourceType::kWebSocket,
            base::BindOnce(&ConnectIfAllowed, frame_id, std::move(factory), url,
                           std::move(headers), std::move(handshake_client),
                           std::move(auth_handler), std::move(header_client)));
      },
      frame->GetGlobalId(), std::move(source_url), std::move(factory));
}

void PopulateFrameBinders(
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map) {
  map->Add<mojom::CosmeticFilters>(base::BindRepeating(
      [](content::RenderFrameHost* frame,
         mojo::PendingReceiver<mojom::CosmeticFilters> receiver) {
        if (!base::FeatureList::IsEnabled(features::kHazeContentBlocker)) {
          return;
        }
        CosmeticFiltersHost::Create(
            frame, std::move(receiver), GetSharedEngine(),
            base::BindRepeating(&IsBlockingOn,
                                base::WrapRefCounted(SettingsFor(
                                    frame->GetBrowserContext()))));
      }));
}

void ConnectWebSocket(
    content::ContentBrowserClient::WebSocketFactory factory,
    const GURL& url,
    const std::optional<std::string>& user_agent,
    mojo::PendingRemote<network::mojom::WebSocketHandshakeClient>
        handshake_client,
    mojo::PendingRemote<network::mojom::TrustedHeaderClient> header_client) {
  std::vector<network::mojom::HttpHeaderPtr> headers;
  if (user_agent) {
    headers.push_back(network::mojom::HttpHeader::New(
        net::HttpRequestHeaders::kUserAgent, *user_agent));
  }
  std::move(factory).Run(url, std::move(headers), std::move(handshake_client),
                         mojo::NullRemote(), std::move(header_client));
}

}  // namespace haze::content_blocker
