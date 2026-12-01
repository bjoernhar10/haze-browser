// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/content_blocker/shields_action.h"

#include "base/functional/bind.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "components/vector_icons/vector_icons.h"
#include "haze/app/grit/haze_strings.h"
#include "haze/browser/content_blocker/shields_bubble.h"
#include "ui/actions/actions.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/image_model.h"
#include "ui/base/models/simple_menu_model.h"
#include "ui/color/color_id.h"

namespace haze::content_blocker {

std::unique_ptr<actions::ActionItem> CreateShieldsAction(
    BrowserWindowInterface* browser) {
  return actions::ActionItem::Builder(
             base::BindRepeating(
                 [](BrowserWindowInterface* browser, actions::ActionItem* item,
                    actions::ActionInvocationContext context) {
                   ShowShieldsBubble(browser);
                 },
                 browser))
      .SetActionId(kActionHazeShields)
      .SetText(l10n_util::GetStringUTF16(IDS_HAZE_SHIELDS_NAME))
      .SetTooltipText(l10n_util::GetStringUTF16(IDS_HAZE_SHIELDS_NAME))
      .SetImage(ui::ImageModel::FromVectorIcon(
          vector_icons::kShieldIcon, ui::kColorIcon,
          ui::SimpleMenuModel::kDefaultIconSize))
      .SetEnabled(true)
      .Build();
}

}  // namespace haze::content_blocker
