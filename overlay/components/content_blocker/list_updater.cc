// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/components/content_blocker/list_updater.h"

#include <string_view>
#include <utility>

#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/rand_util.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "haze/components/content_blocker/prefs.h"
#include "net/base/load_flags.h"
#include "net/base/net_errors.h"
#include "net/http/http_request_headers.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_status_code.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"

namespace haze::content_blocker {

namespace {

// Retries start after a minute and back off to half a day, so a list server
// that is down sees a handful of requests a day from each browser, not more.
constexpr net::BackoffEntry::Policy kBackoffPolicy = {
    .num_errors_to_ignore = 0,
    .initial_delay_ms = 60 * 1000,
    .multiply_factor = 2.0,
    .jitter_factor = 0.2,
    .maximum_backoff_ms = 12 * 60 * 60 * 1000,
    .entry_lifetime_ms = -1,
    .always_use_initial_delay = false,
};

// Spreads the weekly rounds so browsers started at the same moment do not ask
// a list server at the same moment a week later.
constexpr base::TimeDelta kMaxJitter = base::Hours(6);

// The largest list in use is a few MB; anything this size is not a list.
constexpr int64_t kMaxListBytes = 50 * 1024 * 1024;

constexpr char kEtag[] = "etag";
constexpr char kLastModified[] = "last_modified";

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("haze_filter_list_update", R"(
        semantics {
          sender: "Haze content blocker"
          description:
            "Asks the server of each filter list the content blocker uses "
            "(EasyList, EasyPrivacy, uBlock filters, Peter Lowe's list and "
            "lists the user added) whether there is a newer copy, and "
            "downloads it if so."
          trigger:
            "Once a week, not in the first week after the browser is first "
            "started; with backoff after a failure; and right away for a "
            "list the user adds."
          data:
            "The list URL, and the ETag or Last-Modified date of the copy "
            "Haze has, so an unchanged list is not downloaded again. No "
            "cookies, no user data."
          destination: OTHER
          destination_other: "The servers of the filter lists."
        }
        policy {
          cookies_allowed: NO
          setting:
            "Settings > Shields > Update filter lists weekly. Off keeps the "
            "lists Haze has."
          policy_exception_justification: "Haze has no policy for this yet."
        })");

// Runs on a blocking task runner. Accepts `downloaded` as the new copy of
// `path` if it is plausibly a filter list, and reports whether it did.
bool StoreIfList(const base::FilePath& downloaded, const base::FilePath& path) {
  std::string head;
  base::File file(downloaded, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (file.IsValid()) {
    head.resize(1024);
    std::optional<size_t> read = file.ReadAtCurrentPos(
        base::as_writable_byte_span(head));
    head.resize(read.value_or(0));
  }
  file.Close();
  // An error page or a captive portal answers with HTML; a list never starts
  // with markup and never contains NUL bytes.
  std::string_view text(head);
  size_t first = text.find_first_not_of(" \t\r\n");
  bool is_list = !text.empty() && first != std::string_view::npos &&
                 text[first] != '<' &&
                 text.find('\0') == std::string_view::npos;
  if (!is_list || !base::CreateDirectory(path.DirName()) ||
      !base::ReplaceFile(downloaded, path, nullptr)) {
    base::DeleteFile(downloaded);
    return false;
  }
  return true;
}

}  // namespace

ListUpdater::ListUpdater(
    PrefService* local_state,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    SourcesCallback sources,
    base::RepeatingClosure on_lists_changed)
    : local_state_(local_state),
      url_loader_factory_(std::move(url_loader_factory)),
      sources_(std::move(sources)),
      on_lists_changed_(std::move(on_lists_changed)),
      backoff_(&kBackoffPolicy) {}

ListUpdater::~ListUpdater() = default;

void ListUpdater::Start() {
  if (local_state_->GetTime(prefs::kLastUpdate).is_null()) {
    local_state_->SetTime(prefs::kLastUpdate, base::Time::Now());
  }
  pref_registrar_.Init(local_state_);
  pref_registrar_.Add(prefs::kListUpdatesEnabled,
                      base::BindRepeating(&ListUpdater::Schedule,
                                          base::Unretained(this)));
  Schedule();
}

void ListUpdater::FetchMissing() {
  if (local_state_->GetBoolean(prefs::kListUpdatesEnabled) && !in_round_) {
    StartRound(/*only_missing=*/true);
  }
}

void ListUpdater::Schedule() {
  timer_.Stop();
  if (!local_state_->GetBoolean(prefs::kListUpdatesEnabled)) {
    // Turning updates off also ends a round in progress.
    loader_.reset();
    queue_.clear();
    in_round_ = false;
    return;
  }
  if (in_round_) {
    return;
  }
  base::Time due;
  if (backoff_.ShouldRejectRequest()) {
    due = base::Time::Now() + backoff_.GetTimeUntilRelease();
  } else {
    due = local_state_->GetTime(prefs::kLastUpdate) + kInterval +
          base::RandTimeDeltaUpTo(kMaxJitter);
  }
  timer_.Start(FROM_HERE, due,
               base::BindOnce(&ListUpdater::StartRound, base::Unretained(this),
                              /*only_missing=*/false));
}

void ListUpdater::StartRound(bool only_missing) {
  in_round_ = true;
  only_missing_round_ = only_missing;
  round_failed_ = false;
  round_changed_ = false;
  queue_ = sources_.Run();
  if (only_missing) {
    std::erase_if(queue_, [](const Source& source) {
      return base::PathExists(source.path);
    });
  }
  FetchNext();
}

void ListUpdater::FetchNext() {
  if (queue_.empty()) {
    FinishRound();
    return;
  }
  current_ = std::move(queue_.back());
  queue_.pop_back();

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(current_.url);
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  // The validators below decide what is new; the HTTP cache must not.
  request->load_flags = net::LOAD_DISABLE_CACHE;
  const base::DictValue& validators =
      local_state_->GetDict(prefs::kListValidators);
  if (const base::DictValue* known = validators.FindDict(current_.url);
      known && base::PathExists(current_.path)) {
    if (const std::string* etag = known->FindString(kEtag)) {
      request->headers.SetHeader(net::HttpRequestHeaders::kIfNoneMatch, *etag);
    }
    if (const std::string* date = known->FindString(kLastModified)) {
      request->headers.SetHeader(net::HttpRequestHeaders::kIfModifiedSince,
                                 *date);
    }
  }
  loader_ = network::SimpleURLLoader::Create(std::move(request),
                                             kTrafficAnnotation);
  loader_->SetAllowHttpErrorResults(true);
  loader_->DownloadToTempFile(
      url_loader_factory_.get(),
      base::BindOnce(&ListUpdater::OnDownloaded, weak_factory_.GetWeakPtr()),
      kMaxListBytes);
}

void ListUpdater::OnDownloaded(base::FilePath downloaded) {
  int status = 0;
  std::string etag;
  std::string last_modified;
  if (loader_->ResponseInfo() && loader_->ResponseInfo()->headers) {
    const net::HttpResponseHeaders& headers = *loader_->ResponseInfo()->headers;
    status = headers.response_code();
    etag = headers.GetNormalizedHeader("ETag").value_or("");
    last_modified = headers.GetNormalizedHeader("Last-Modified").value_or("");
  }
  loader_.reset();

  if (status == net::HTTP_NOT_MODIFIED) {
    if (!downloaded.empty()) {
      base::ThreadPool::PostTask(FROM_HERE, {base::MayBlock()},
                                 base::GetDeleteFileCallback(downloaded));
    }
    FetchNext();
    return;
  }
  if (status != net::HTTP_OK || downloaded.empty()) {
    round_failed_ = true;
    if (!downloaded.empty()) {
      base::ThreadPool::PostTask(FROM_HERE, {base::MayBlock()},
                                 base::GetDeleteFileCallback(downloaded));
    }
    FetchNext();
    return;
  }

  // Validators are only kept for a copy that made it to disk; see OnStored.
  base::DictValue fresh;
  if (!etag.empty()) {
    fresh.Set(kEtag, etag);
  }
  if (!last_modified.empty()) {
    fresh.Set(kLastModified, last_modified);
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(&StoreIfList, downloaded, current_.path),
      base::BindOnce(
          [](base::WeakPtr<ListUpdater> self, std::string url,
             base::DictValue fresh, bool stored) {
            if (!self) {
              return;
            }
            if (stored) {
              ScopedDictPrefUpdate(self->local_state_, prefs::kListValidators)
                  ->Set(url, std::move(fresh));
            }
            self->OnStored(stored);
          },
          weak_factory_.GetWeakPtr(), current_.url, std::move(fresh)));
}

void ListUpdater::OnStored(bool changed) {
  if (changed) {
    round_changed_ = true;
  } else {
    round_failed_ = true;
  }
  FetchNext();
}

void ListUpdater::FinishRound() {
  in_round_ = false;
  // A round for lists just added is not the weekly one; it neither moves the
  // weekly date nor counts against the backoff.
  if (!only_missing_round_) {
    backoff_.InformOfRequest(!round_failed_);
    if (!round_failed_) {
      local_state_->SetTime(prefs::kLastUpdate, base::Time::Now());
    }
  }
  if (round_changed_) {
    on_lists_changed_.Run();
  }
  Schedule();
}

}  // namespace haze::content_blocker
