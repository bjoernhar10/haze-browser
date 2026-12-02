// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

//! The cxx bridge between haze::content_blocker::Engine and adblock-rust.
//! engine.h is the API; nothing outside this directory uses the bridge.

use std::collections::HashSet;

use adblock::lists::{FilterSet, ParseOptions};
use adblock::request::Request;
use adblock::resources::Resource;
use adblock::url_parser::ResolvesDomain;

#[cxx::bridge(namespace = "haze::content_blocker::internal")]
mod ffi {
    /// adblock's BlockerResult, flattened for C++.
    struct MatchResult {
        /// A blocking rule matched and no exception overrides it.
        block: bool,
        /// The data: URL a $redirect rule asks for, or empty.
        redirect: String,
    }

    /// The element hiding rules for one page's URL.
    struct CosmeticResources {
        /// Selectors to hide, from rules naming the page's host.
        hide_selectors: Vec<String>,
        /// Class and id selectors generic rules must not hide on this page.
        exceptions: Vec<String>,
        /// A $generichide exception: no generic rules on this page.
        generichide: bool,
    }

    extern "Rust" {
        type FilterSetBuilder;
        type Engine;

        fn new_filter_set() -> Box<FilterSetBuilder>;
        fn add_list(self: &mut FilterSetBuilder, list: &[u8]);
        fn build_engine(filter_set: Box<FilterSetBuilder>) -> Box<Engine>;

        fn use_resources(self: &mut Engine, resources_json: &str) -> bool;
        fn match_request(
            self: &Engine,
            url: &str,
            source_url: &str,
            request_type: &str,
        ) -> MatchResult;
        fn url_cosmetic_resources(self: &Engine, url: &str) -> CosmeticResources;
        fn hidden_class_id_selectors(
            self: &Engine,
            classes: Vec<String>,
            ids: Vec<String>,
            exceptions: Vec<String>,
        ) -> Vec<String>;
    }

    unsafe extern "C++" {
        include!("haze/components/content_blocker/domain_resolver.h");

        fn RegistrableDomainLength(host: &str) -> usize;
        fn IsPublicSuffix(domain: &str) -> bool;
    }
}

/// Chromium's copy of the Public Suffix List (net's registry_controlled_domains)
/// in place of the one adblock would embed.
struct ChromiumDomainResolver;

impl ResolvesDomain for ChromiumDomainResolver {
    fn get_host_domain(&self, host: &str) -> (usize, usize) {
        match ffi::RegistrableDomainLength(host) {
            0 => (0, host.len()),
            length => (host.len() - length, host.len()),
        }
    }

    fn is_public_suffix(&self, domain: &str) -> bool {
        ffi::IsPublicSuffix(domain)
    }
}

/// adblock panics on its first URL if no resolver is set. Setting it again
/// fails harmlessly, so every entry point that can parse a URL calls this.
fn ensure_domain_resolver() {
    let _ = adblock::url_parser::set_domain_resolver(Box::new(ChromiumDomainResolver));
}

pub struct FilterSetBuilder(FilterSet);
pub struct Engine(adblock::Engine);

fn new_filter_set() -> Box<FilterSetBuilder> {
    Box::new(FilterSetBuilder(FilterSet::new(false)))
}

impl FilterSetBuilder {
    fn add_list(&mut self, list: &[u8]) {
        ensure_domain_resolver();
        // A list is text from a third party; a stray invalid byte should cost
        // one rule, not the list.
        let text = String::from_utf8_lossy(list).into_owned();
        self.0.add_filter_list(text, ParseOptions::default());
    }
}

fn build_engine(filter_set: Box<FilterSetBuilder>) -> Box<Engine> {
    ensure_domain_resolver();
    Box::new(Engine(adblock::Engine::new_with_filter_set(filter_set.0)))
}

impl Engine {
    fn use_resources(&mut self, resources_json: &str) -> bool {
        match serde_json::from_str::<Vec<Resource>>(resources_json) {
            Ok(resources) => {
                self.0.use_resources(resources);
                true
            }
            Err(_) => false,
        }
    }

    fn match_request(&self, url: &str, source_url: &str, request_type: &str) -> ffi::MatchResult {
        ensure_domain_resolver();
        // adblock only uses the method for $method rules; the API has none.
        let Ok(request) = Request::new(url, source_url, request_type, "") else {
            return ffi::MatchResult { block: false, redirect: String::new() };
        };
        let result = self.0.check_network_request(&request);
        ffi::MatchResult {
            block: result.should_block(),
            redirect: result.redirect.unwrap_or_default(),
        }
    }

    fn url_cosmetic_resources(&self, url: &str) -> ffi::CosmeticResources {
        ensure_domain_resolver();
        let resources = self.0.url_cosmetic_resources(url);
        ffi::CosmeticResources {
            hide_selectors: resources.hide_selectors.into_iter().collect(),
            exceptions: resources.exceptions.into_iter().collect(),
            generichide: resources.generichide,
        }
    }

    fn hidden_class_id_selectors(
        &self,
        classes: Vec<String>,
        ids: Vec<String>,
        exceptions: Vec<String>,
    ) -> Vec<String> {
        let exceptions: HashSet<String> = exceptions.into_iter().collect();
        self.0.hidden_class_id_selectors(classes, ids, &exceptions)
    }
}
