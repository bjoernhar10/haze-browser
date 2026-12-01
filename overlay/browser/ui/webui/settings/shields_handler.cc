// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/ui/webui/settings/shields_handler.h"

#include <algorithm>
#include <string>

#include "base/functional/bind.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/content_settings/core/common/content_settings.h"
#include "components/content_settings/core/common/content_settings_pattern.h"
#include "components/content_settings/core/common/content_settings_types.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "content/public/browser/web_ui_data_source.h"
#include "haze/app/grit/haze_strings.h"
#include "haze/components/content_blocker/prefs.h"
#include "haze/third_party/filter_lists/catalog.h"
#include "ui/base/webui/web_ui_util.h"
#include "url/gurl.h"

namespace haze {

namespace {

namespace prefs = content_blocker::prefs;

PrefService* LocalState() {
  return g_browser_process->local_state();
}

bool ListContains(const base::ListValue& list, const std::string& value) {
  return std::ranges::any_of(list, [&value](const base::Value& item) {
    return item.is_string() && item.GetString() == value;
  });
}

}  // namespace

ShieldsHandler::ShieldsHandler(Profile* profile) : profile_(profile) {}

ShieldsHandler::~ShieldsHandler() = default;

// static
void ShieldsHandler::AddStrings(content::WebUIDataSource* html_source) {
  static constexpr webui::LocalizedString kStrings[] = {
      {"hazeShieldsPageTitle", IDS_HAZE_SHIELDS_NAME},
      {"hazeShieldsUpdates", IDS_HAZE_SHIELDS_SETTINGS_UPDATES},
      {"hazeShieldsUpdatesDescription",
       IDS_HAZE_SHIELDS_SETTINGS_UPDATES_DESCRIPTION},
      {"hazeShieldsLists", IDS_HAZE_SHIELDS_SETTINGS_LISTS},
      {"hazeShieldsAddList", IDS_HAZE_SHIELDS_SETTINGS_ADD_LIST},
      {"hazeShieldsAddListInvalid", IDS_HAZE_SHIELDS_SETTINGS_ADD_LIST_INVALID},
      {"hazeShieldsAdd", IDS_HAZE_SHIELDS_SETTINGS_ADD},
      {"hazeShieldsRemove", IDS_HAZE_SHIELDS_SETTINGS_REMOVE},
      {"hazeShieldsRules", IDS_HAZE_SHIELDS_SETTINGS_RULES},
      {"hazeShieldsRulesDescription",
       IDS_HAZE_SHIELDS_SETTINGS_RULES_DESCRIPTION},
      {"hazeShieldsSave", IDS_HAZE_SHIELDS_SETTINGS_SAVE},
      {"hazeShieldsExceptions", IDS_HAZE_SHIELDS_SETTINGS_EXCEPTIONS},
      {"hazeShieldsNoExceptions", IDS_HAZE_SHIELDS_SETTINGS_NO_EXCEPTIONS},
  };
  html_source->AddLocalizedStrings(kStrings);
}

void ShieldsHandler::RegisterMessages() {
  auto add = [this](const char* name, void (ShieldsHandler::*handler)(
                                          const base::ListValue&)) {
    web_ui()->RegisterMessageCallback(
        name, base::BindRepeating(handler, base::Unretained(this)));
  };
  add("hazeGetShieldsState", &ShieldsHandler::HandleGetState);
  add("hazeSetUpdatesEnabled", &ShieldsHandler::HandleSetUpdatesEnabled);
  add("hazeSetListEnabled", &ShieldsHandler::HandleSetListEnabled);
  add("hazeAddCustomList", &ShieldsHandler::HandleAddCustomList);
  add("hazeRemoveCustomList", &ShieldsHandler::HandleRemoveCustomList);
  add("hazeSetCustomRules", &ShieldsHandler::HandleSetCustomRules);
  add("hazeRemoveShieldsException", &ShieldsHandler::HandleRemoveException);
}

void ShieldsHandler::OnJavascriptAllowed() {
  local_state_registrar_.Init(LocalState());
  for (const char* pref :
       {prefs::kListUpdatesEnabled, prefs::kDisabledLists,
        prefs::kCustomListUrls, prefs::kCustomRules}) {
    local_state_registrar_.Add(pref,
                               base::BindRepeating(&ShieldsHandler::SendState,
                                                   base::Unretained(this)));
  }
  content_settings_observation_.Observe(
      HostContentSettingsMapFactory::GetForProfile(profile_));
}

void ShieldsHandler::OnJavascriptDisallowed() {
  local_state_registrar_.RemoveAll();
  content_settings_observation_.Reset();
}

void ShieldsHandler::OnContentSettingChanged(
    const ContentSettingsPattern& primary_pattern,
    const ContentSettingsPattern& secondary_pattern,
    ContentSettingsTypeSet content_type_set) {
  if (content_type_set.Contains(ContentSettingsType::HAZE_CONTENT_BLOCKER)) {
    SendState();
  }
}

base::DictValue ShieldsHandler::GetState() const {
  PrefService* local_state = LocalState();
  const base::ListValue& disabled = local_state->GetList(prefs::kDisabledLists);
  base::ListValue lists;
  for (const filter_lists::DefaultList& list : filter_lists::kDefaultLists) {
    lists.Append(base::DictValue()
                     .Set("id", list.id)
                     .Set("title", list.title)
                     .Set("enabled", !ListContains(disabled, list.id)));
  }

  // Only the user's own exceptions; a policy or an extension cannot be
  // removed here.
  base::ListValue exceptions;
  for (const ContentSettingPatternSource& entry :
       HostContentSettingsMapFactory::GetForProfile(profile_)
           ->GetSettingsForOneType(ContentSettingsType::HAZE_CONTENT_BLOCKER)) {
    if (entry.GetContentSetting() == CONTENT_SETTING_ALLOW &&
        entry.source == content_settings::mojom::ProviderType::kPrefProvider) {
      exceptions.Append(entry.primary_pattern.ToString());
    }
  }

  return base::DictValue()
      .Set("updatesEnabled", local_state->GetBoolean(prefs::kListUpdatesEnabled))
      .Set("lists", std::move(lists))
      .Set("customListUrls",
           local_state->GetList(prefs::kCustomListUrls).Clone())
      .Set("customRules", local_state->GetString(prefs::kCustomRules))
      .Set("exceptions", std::move(exceptions));
}

void ShieldsHandler::SendState() {
  FireWebUIListener("haze-shields-state-changed", GetState());
}

void ShieldsHandler::HandleGetState(const base::ListValue& args) {
  AllowJavascript();
  ResolveJavascriptCallback(args[0], GetState());
}

void ShieldsHandler::HandleSetUpdatesEnabled(const base::ListValue& args) {
  if (args.size() == 1 && args[0].is_bool()) {
    LocalState()->SetBoolean(prefs::kListUpdatesEnabled, args[0].GetBool());
  }
}

void ShieldsHandler::HandleSetListEnabled(const base::ListValue& args) {
  if (args.size() != 2 || !args[0].is_string() || !args[1].is_bool()) {
    return;
  }
  const std::string& id = args[0].GetString();
  if (!std::ranges::any_of(filter_lists::kDefaultLists,
                           [&id](const filter_lists::DefaultList& list) {
                             return id == list.id;
                           })) {
    return;
  }
  ScopedListPrefUpdate disabled(LocalState(), prefs::kDisabledLists);
  disabled->EraseValue(base::Value(id));
  if (!args[1].GetBool()) {
    disabled->Append(id);
  }
}

void ShieldsHandler::HandleAddCustomList(const base::ListValue& args) {
  AllowJavascript();
  GURL url(args.size() == 2 && args[1].is_string() ? args[1].GetString()
                                                     : std::string());
  bool valid = url.is_valid() && url.SchemeIsHTTPOrHTTPS();
  if (valid &&
      !ListContains(LocalState()->GetList(prefs::kCustomListUrls), url.spec())) {
    ScopedListPrefUpdate(LocalState(), prefs::kCustomListUrls)
        ->Append(url.spec());
  }
  ResolveJavascriptCallback(args[0], base::Value(valid));
}

void ShieldsHandler::HandleRemoveCustomList(const base::ListValue& args) {
  if (args.size() == 1 && args[0].is_string()) {
    ScopedListPrefUpdate(LocalState(), prefs::kCustomListUrls)
        ->EraseValue(args[0]);
  }
}

void ShieldsHandler::HandleSetCustomRules(const base::ListValue& args) {
  if (args.size() == 1 && args[0].is_string()) {
    LocalState()->SetString(prefs::kCustomRules, args[0].GetString());
  }
}

void ShieldsHandler::HandleRemoveException(const base::ListValue& args) {
  if (args.size() != 1 || !args[0].is_string()) {
    return;
  }
  ContentSettingsPattern pattern =
      ContentSettingsPattern::FromString(args[0].GetString());
  if (!pattern.IsValid()) {
    return;
  }
  HostContentSettingsMapFactory::GetForProfile(profile_)
      ->SetContentSettingCustomScope(
          pattern, ContentSettingsPattern::Wildcard(),
          ContentSettingsType::HAZE_CONTENT_BLOCKER, CONTENT_SETTING_DEFAULT);
}

}  // namespace haze
