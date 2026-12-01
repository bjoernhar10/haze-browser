// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/content/blocking_url_loader_factory.h"

#include <memory>
#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "base/test/task_environment.h"
#include "haze/components/content_blocker/shared_engine.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "net/traffic_annotation/network_traffic_annotation_test_helper.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/test/test_url_loader_client.h"
#include "services/network/test/test_url_loader_factory.h"
#include "services/network/test/test_utils.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace haze::content_blocker {
namespace {

using network::mojom::RequestDestination;

constexpr char kPage[] = "https://news.example/";

class HazeBlockingURLLoaderFactoryTest : public testing::Test {
 protected:
  void SetUp() override {
    engine_.Update(base::BindOnce(
        [] { return std::vector<std::string>{"||ads.example^\n"}; }));

    BlockingURLLoaderFactory::Context context;
    context.initiator = url::Origin::Create(GURL(kPage));
    context.top_frame_origin = context.initiator;
    context.on_blocked =
        base::BindRepeating([](int* blocked) { ++*blocked; }, &blocked_);
    network::URLLoaderFactoryBuilder builder;
    BlockingURLLoaderFactory::Install(
        engine_,
        base::BindRepeating([](const bool* on, const GURL&) { return *on; },
                            &blocking_on_),
        context, builder);
    std::move(builder).Finish(factory_.BindNewPipeAndPassReceiver(),
                              network_.GetSafeWeakWrapper());
  }

  // Starts a request; the client reports how it ended.
  network::TestURLLoaderClient& Start(
      const char* url,
      RequestDestination destination = RequestDestination::kScript) {
    network::ResourceRequest request;
    request.url = GURL(url);
    request.destination = destination;
    request.request_initiator = url::Origin::Create(GURL(kPage));
    clients_.push_back(std::make_unique<network::TestURLLoaderClient>());
    loaders_.emplace_back();
    factory_->CreateLoaderAndStart(
        loaders_.back().BindNewPipeAndPassReceiver(), /*request_id=*/0,
        /*options=*/0, request, clients_.back()->CreateRemote(),
        net::MutableNetworkTrafficAnnotationTag(TRAFFIC_ANNOTATION_FOR_TESTS));
    return *clients_.back();
  }

  int Load(const char* url,
           RequestDestination destination = RequestDestination::kScript) {
    network::TestURLLoaderClient& client = Start(url, destination);
    client.RunUntilComplete();
    return client.completion_status().error_code;
  }

  base::test::TaskEnvironment task_environment_;
  SharedEngine engine_;
  network::TestURLLoaderFactory network_;
  mojo::Remote<network::mojom::URLLoaderFactory> factory_;
  bool blocking_on_ = true;
  int blocked_ = 0;
  std::vector<std::unique_ptr<network::TestURLLoaderClient>> clients_;
  std::vector<mojo::Remote<network::mojom::URLLoader>> loaders_;
};

TEST_F(HazeBlockingURLLoaderFactoryTest, BlocksListedRequests) {
  EXPECT_EQ(Load("https://ads.example/a.js"), net::ERR_BLOCKED_BY_CLIENT);
  EXPECT_EQ(Load("https://ads.example/frame.html", RequestDestination::kIframe),
            net::ERR_BLOCKED_BY_CLIENT);
  EXPECT_EQ(Load("https://ads.example/w.js", RequestDestination::kWorker),
            net::ERR_BLOCKED_BY_CLIENT);
  // Blocked requests never reach the network, and each is counted once.
  EXPECT_EQ(network_.total_requests(), 0u);
  EXPECT_EQ(blocked_, 3);
}

TEST_F(HazeBlockingURLLoaderFactoryTest, PassesOtherRequestsOn) {
  network_.AddResponse("https://cdn.example/a.js", "ok");
  EXPECT_EQ(Load("https://cdn.example/a.js"), net::OK);
  EXPECT_EQ(blocked_, 0);
}

TEST_F(HazeBlockingURLLoaderFactoryTest, BlocksARedirectIntoTheList) {
  net::RedirectInfo redirect;
  redirect.new_url = GURL("https://ads.example/pixel.gif");
  redirect.status_code = 302;
  network::TestURLLoaderFactory::Redirects redirects;
  redirects.emplace_back(redirect, network::CreateURLResponseHead(net::HTTP_FOUND));
  network_.AddResponse(GURL("https://cdn.example/r"),
                       network::CreateURLResponseHead(net::HTTP_OK), "",
                       network::URLLoaderCompletionStatus(net::OK),
                       std::move(redirects),
                       network::TestURLLoaderFactory::
                           kResponseOnlyRedirectsNoDestination);

  network::TestURLLoaderClient& client =
      Start("https://cdn.example/r", RequestDestination::kImage);
  client.RunUntilComplete();
  EXPECT_FALSE(client.has_received_redirect());
  EXPECT_EQ(client.completion_status().error_code, net::ERR_BLOCKED_BY_CLIENT);
  EXPECT_EQ(blocked_, 1);
}

TEST_F(HazeBlockingURLLoaderFactoryTest, LetsAnAllowedRedirectThrough) {
  net::RedirectInfo redirect;
  redirect.new_url = GURL("https://cdn2.example/a.js");
  redirect.status_code = 302;
  network::TestURLLoaderFactory::Redirects redirects;
  redirects.emplace_back(redirect, network::CreateURLResponseHead(net::HTTP_FOUND));
  network_.AddResponse(GURL("https://cdn.example/r"),
                       network::CreateURLResponseHead(net::HTTP_OK), "",
                       network::URLLoaderCompletionStatus(net::OK),
                       std::move(redirects),
                       network::TestURLLoaderFactory::
                           kResponseOnlyRedirectsNoDestination);

  network::TestURLLoaderClient& client = Start("https://cdn.example/r");
  client.RunUntilRedirectReceived();
  EXPECT_EQ(client.redirect_info().new_url,
            GURL("https://cdn2.example/a.js"));
}

TEST_F(HazeBlockingURLLoaderFactoryTest, AnExceptionForThePageLetsAllThrough) {
  blocking_on_ = false;
  network_.AddResponse("https://ads.example/a.js", "ok");
  EXPECT_EQ(Load("https://ads.example/a.js"), net::OK);
}

TEST_F(HazeBlockingURLLoaderFactoryTest, TopLevelNavigationsAreLeftAlone) {
  network_.AddResponse("https://ads.example/", "page");
  EXPECT_EQ(Load("https://ads.example/", RequestDestination::kDocument),
            net::OK);
}

// A navigation drops its factory right after starting its request.
TEST_F(HazeBlockingURLLoaderFactoryTest, RequestsOutliveTheFactoryPipe) {
  network::TestURLLoaderClient& client = Start("https://cdn.example/late.js");
  factory_.reset();
  task_environment_.RunUntilIdle();
  network_.AddResponse("https://cdn.example/late.js", "ok");
  client.RunUntilComplete();
  EXPECT_EQ(client.completion_status().error_code, net::OK);
}

TEST(HazeContentBlockerResourceTypeTest, FollowsTheFetchDestination) {
  auto type = [](RequestDestination destination, bool keepalive = false) {
    network::ResourceRequest request;
    request.destination = destination;
    request.keepalive = keepalive;
    return ResourceTypeForRequest(request);
  };
  EXPECT_EQ(type(RequestDestination::kIframe), ResourceType::kSubdocument);
  EXPECT_EQ(type(RequestDestination::kScript), ResourceType::kScript);
  EXPECT_EQ(type(RequestDestination::kSharedWorker), ResourceType::kScript);
  EXPECT_EQ(type(RequestDestination::kStyle), ResourceType::kStylesheet);
  EXPECT_EQ(type(RequestDestination::kImage), ResourceType::kImage);
  EXPECT_EQ(type(RequestDestination::kFont), ResourceType::kFont);
  EXPECT_EQ(type(RequestDestination::kVideo), ResourceType::kMedia);
  EXPECT_EQ(type(RequestDestination::kEmbed), ResourceType::kObject);
  EXPECT_EQ(type(RequestDestination::kEmpty), ResourceType::kXmlHttpRequest);
  EXPECT_EQ(type(RequestDestination::kEmpty, /*keepalive=*/true),
            ResourceType::kPing);
  EXPECT_EQ(type(RequestDestination::kManifest), ResourceType::kOther);
}

}  // namespace
}  // namespace haze::content_blocker
