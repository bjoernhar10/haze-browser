// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <memory>
#include <set>
#include <string>

#include "base/strings/strcat.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/test/base/chrome_test_utils.h"
#include "chrome/test/base/platform_browser_test.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "haze/browser/content_blocker/content_blocker_hooks.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "net/test/embedded_test_server/http_response.h"
#include "url/gurl.h"

namespace haze::content_blocker {
namespace {

// A page on page.test that loads from ads.test, which the test list blocks,
// as an image, a frame, a script, an XHR-style fetch and from a dedicated
// worker, and one image from its own host that nothing blocks.
// window.done resolves once every load has finished, either way.
constexpr char kPage[] = R"(<!doctype html>
<script>
  const ads = 'http://ads.test:' + location.port;
  const settled = (element) => new Promise(
      (done) => { element.onload = done; element.onerror = done; });
  const image = new Image();
  const loads = [settled(image)];
  image.src = ads + '/image.png';
  const own = new Image();
  loads.push(settled(own));
  own.src = '/own.png';
  const frame = document.createElement('iframe');
  loads.push(settled(frame));
  frame.src = ads + '/frame.html';
  document.documentElement.append(frame);
  const script = document.createElement('script');
  loads.push(settled(script));
  script.src = ads + '/script.js';
  document.documentElement.append(script);
  loads.push(fetch(ads + '/fetch', {mode: 'no-cors'}).catch(() => {}));
  const worker = new Worker('/worker.js');
  loads.push(new Promise((done) => { worker.onmessage = done; }));
  worker.postMessage(ads + '/from-worker');
  window.done = Promise.all(loads).then(() => true);
</script>)";

constexpr char kWorker[] = R"(
onmessage = (event) => fetch(event.data, {mode: 'no-cors'})
    .then(() => postMessage('loaded'), () => postMessage('blocked'));
)";

class HazeContentBlockerBrowserTest : public PlatformBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    PlatformBrowserTest::SetUpOnMainThread();
    SetListsForTesting({"||ads.test^\n"});
    host_resolver()->AddRule("*", "127.0.0.1");
    embedded_test_server()->RegisterRequestMonitor(base::BindRepeating(
        &HazeContentBlockerBrowserTest::Record, base::Unretained(this)));
    embedded_test_server()->RegisterRequestHandler(
        base::BindRepeating(&HazeContentBlockerBrowserTest::Serve));
    ASSERT_TRUE(embedded_test_server()->Start());
  }

  GURL PageUrl() {
    return embedded_test_server()->GetURL("page.test", "/page.html");
  }

  // Loads the page and waits until all its loads have ended.
  void LoadPage() {
    content::WebContents* web_contents =
        chrome_test_utils::GetActiveWebContents(this);
    ASSERT_TRUE(content::NavigateToURL(web_contents, PageUrl()));
    EXPECT_EQ(true, content::EvalJs(web_contents, "window.done"));
  }

  // Requests the server received, as host + path, ports left out.
  std::set<std::string> Received() {
    base::AutoLock lock(lock_);
    return received_;
  }

 private:
  // Runs on the server's thread.
  void Record(const net::test_server::HttpRequest& request) {
    std::string host = request.headers.contains("Host")
                           ? request.headers.at("Host")
                           : std::string();
    host = host.substr(0, host.find(':'));
    base::AutoLock lock(lock_);
    received_.insert(base::StrCat({host, request.relative_url}));
  }

  static std::unique_ptr<net::test_server::HttpResponse> Serve(
      const net::test_server::HttpRequest& request) {
    auto response = std::make_unique<net::test_server::BasicHttpResponse>();
    if (request.relative_url == "/page.html") {
      response->set_content_type("text/html");
      response->set_content(kPage);
    } else if (request.relative_url == "/worker.js") {
      response->set_content_type("text/javascript");
      response->set_content(kWorker);
    } else {
      response->set_content_type("text/plain");
    }
    return response;
  }

  base::Lock lock_;
  std::set<std::string> received_ GUARDED_BY(lock_);
};

IN_PROC_BROWSER_TEST_F(HazeContentBlockerBrowserTest,
                       BlocksInFramesSubresourcesAndWorkers) {
  LoadPage();
  std::set<std::string> received = Received();
  EXPECT_TRUE(received.contains("page.test/own.png"));
  EXPECT_TRUE(received.contains("page.test/worker.js"));
  for (const char* blocked :
       {"ads.test/image.png", "ads.test/frame.html", "ads.test/script.js",
        "ads.test/fetch", "ads.test/from-worker"}) {
    EXPECT_FALSE(received.contains(blocked)) << blocked;
  }
}

IN_PROC_BROWSER_TEST_F(HazeContentBlockerBrowserTest,
                       AnExceptionForTheSiteLetsEverythingLoad) {
  HostContentSettingsMapFactory::GetForProfile(
          chrome_test_utils::GetProfile(this))
      ->SetContentSettingDefaultScope(
          PageUrl(), PageUrl(), ContentSettingsType::HAZE_CONTENT_BLOCKER,
          CONTENT_SETTING_ALLOW);
  LoadPage();
  std::set<std::string> received = Received();
  for (const char* loaded :
       {"ads.test/image.png", "ads.test/frame.html", "ads.test/script.js",
        "ads.test/fetch", "ads.test/from-worker"}) {
    EXPECT_TRUE(received.contains(loaded)) << loaded;
  }
}

// The exception is per site: it does not carry over to another page.
IN_PROC_BROWSER_TEST_F(HazeContentBlockerBrowserTest,
                       AnExceptionStaysWithItsSite) {
  GURL other = embedded_test_server()->GetURL("other.test", "/page.html");
  HostContentSettingsMapFactory::GetForProfile(
          chrome_test_utils::GetProfile(this))
      ->SetContentSettingDefaultScope(
          other, other, ContentSettingsType::HAZE_CONTENT_BLOCKER,
          CONTENT_SETTING_ALLOW);
  LoadPage();
  EXPECT_FALSE(Received().contains("ads.test/image.png"));
}

}  // namespace
}  // namespace haze::content_blocker
