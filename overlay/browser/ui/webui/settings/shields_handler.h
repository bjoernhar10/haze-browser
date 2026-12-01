// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef HAZE_BROWSER_UI_WEBUI_SETTINGS_SHIELDS_HANDLER_H_
#define HAZE_BROWSER_UI_WEBUI_SETTINGS_SHIELDS_HANDLER_H_

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/values.h"
#include "chrome/browser/ui/webui/settings/settings_page_ui_handler.h"
#include "components/content_settings/core/browser/content_settings_observer.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/prefs/pref_change_registrar.h"

class Profile;

namespace content {
class WebUIDataSource;
}

namespace haze {

// chrome://settings/shields: the content blocker's lists, updates and rules
// (local state, shared by every profile) and the profile's sites with Shields
// off (the HAZE_CONTENT_BLOCKER content setting).
class ShieldsHandler : public settings::SettingsPageUIHandler,
                       public content_settings::Observer {
 public:
  explicit ShieldsHandler(Profile* profile);
  ShieldsHandler(const ShieldsHandler&) = delete;
  ShieldsHandler& operator=(const ShieldsHandler&) = delete;
  ~ShieldsHandler() override;

  // The page's strings, from settings' AddLocalizedStrings.
  static void AddStrings(content::WebUIDataSource* html_source);

  // settings::SettingsPageUIHandler:
  void RegisterMessages() override;
  void OnJavascriptAllowed() override;
  void OnJavascriptDisallowed() override;

 private:
  // content_settings::Observer:
  void OnContentSettingChanged(
      const ContentSettingsPattern& primary_pattern,
      const ContentSettingsPattern& secondary_pattern,
      ContentSettingsTypeSet content_type_set) override;

  base::DictValue GetState() const;
  void SendState();

  void HandleGetState(const base::ListValue& args);
  void HandleSetUpdatesEnabled(const base::ListValue& args);
  void HandleSetListEnabled(const base::ListValue& args);
  void HandleAddCustomList(const base::ListValue& args);
  void HandleRemoveCustomList(const base::ListValue& args);
  void HandleSetCustomRules(const base::ListValue& args);
  void HandleRemoveException(const base::ListValue& args);

  const raw_ptr<Profile> profile_;
  PrefChangeRegistrar local_state_registrar_;
  base::ScopedObservation<HostContentSettingsMap, content_settings::Observer>
      content_settings_observation_{this};
};

}  // namespace haze

#endif  // HAZE_BROWSER_UI_WEBUI_SETTINGS_SHIELDS_HANDLER_H_
