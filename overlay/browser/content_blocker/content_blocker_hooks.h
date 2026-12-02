// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_CONTENT_BLOCKER_CONTENT_BLOCKER_HOOKS_H_
#define HAZE_BROWSER_CONTENT_BLOCKER_CONTENT_BLOCKER_HOOKS_H_

#include <optional>
#include <string>

#include "content/public/browser/content_browser_client.h"
#include "mojo/public/cpp/bindings/binder_map.h"

class GURL;

namespace content {
class BrowserContext;
class RenderFrameHost;
}  // namespace content

namespace net {
class IsolationInfo;
}

namespace network {
class URLLoaderFactoryBuilder;
}

namespace url {
class Origin;
}

// What ChromeContentBrowserClient calls; everything else of the content
// blocker is behind these.
namespace haze::content_blocker {

class SharedEngine;

// From WillCreateURLLoaderFactory(): puts the blocking proxy in front of the
// factory, for every type that loads on behalf of a page or worker.
void MaybeProxyURLLoaderFactory(
    content::BrowserContext* browser_context,
    content::RenderFrameHost* frame,
    content::ContentBrowserClient::URLLoaderFactoryType type,
    const url::Origin& request_initiator,
    const net::IsolationInfo& isolation_info,
    network::URLLoaderFactoryBuilder& factory_builder);

// From WillInterceptWebSocket(): whether WebSockets from `frame` should come
// through CreateWebSocket(), so they can be checked.
bool WillInterceptWebSocket(content::RenderFrameHost* frame);

// From CreateWebSocket(): wraps `factory` so the connection is only made if
// the engine lets `url` through. Returns `factory` unchanged when blocking is
// off for the page.
content::ContentBrowserClient::WebSocketFactory WrapWebSocketFactory(
    content::RenderFrameHost* frame,
    const GURL& url,
    content::ContentBrowserClient::WebSocketFactory factory);

// From CreateWebSocket(), when no extension proxies the socket: connects it
// the way content does without an embedder.
void ConnectWebSocket(
    content::ContentBrowserClient::WebSocketFactory factory,
    const GURL& url,
    const std::optional<std::string>& user_agent,
    mojo::PendingRemote<network::mojom::WebSocketHandshakeClient>
        handshake_client,
    mojo::PendingRemote<network::mojom::TrustedHeaderClient> header_client);

// From PopulateChromeFrameBinders(): lets each frame's renderer ask for its
// element hiding CSS (mojom::CosmeticFilters).
void PopulateFrameBinders(
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map);

// The engine every profile shares, built from the bundled lists the first
// time it is needed.
const SharedEngine& GetSharedEngine();

// Replaces the lists the shared engine is built from, for browser tests.
void SetListsForTesting(std::vector<std::string> lists);

}  // namespace haze::content_blocker

#endif  // HAZE_BROWSER_CONTENT_BLOCKER_CONTENT_BLOCKER_HOOKS_H_
