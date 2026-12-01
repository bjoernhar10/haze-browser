// Copyright 2026 The Haze Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "haze/browser/content_blocker/shields_bubble.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "content/public/browser/web_contents.h"
#include "haze/app/grit/haze_strings.h"
#include "haze/browser/content_blocker/shields_tab_helper.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/widget/widget.h"

namespace haze::content_blocker {

namespace {

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kShieldsSiteCheckbox);

// The settings page the link opens: chrome://settings/shields.
constexpr char kShieldsSettingsPage[] = "shields";

// Applies the site switch when the bubble is confirmed.
class ShieldsBubbleDelegate : public ui::DialogModelDelegate {
 public:
  explicit ShieldsBubbleDelegate(content::WebContents* web_contents)
      : web_contents_(web_contents->GetWeakPtr()) {}

  void OnOk() {
    if (!web_contents_) {
      return;
    }
    ShieldsTabHelper::FromWebContents(web_contents_.get())
        ->SetBlockingOnForSite(
            dialog_model()->GetCheckboxByUniqueId(kShieldsSiteCheckbox)
                ->is_checked());
  }

 private:
  base::WeakPtr<content::WebContents> web_contents_;
};

}  // namespace

void ShowShieldsBubble(BrowserWindowInterface* browser) {
  BrowserView* browser_view = BrowserView::GetBrowserViewForBrowser(browser);
  content::WebContents* web_contents =
      browser->GetTabStripModel()->GetActiveWebContents();
  if (!browser_view || !web_contents) {
    return;
  }
  ShieldsTabHelper::CreateForWebContents(web_contents);
  ShieldsTabHelper* helper = ShieldsTabHelper::FromWebContents(web_contents);

  auto delegate = std::make_unique<ShieldsBubbleDelegate>(web_contents);
  ShieldsBubbleDelegate* delegate_ptr = delegate.get();
  std::unique_ptr<ui::DialogModel> dialog =
      ui::DialogModel::Builder(std::move(delegate))
          .SetTitle(l10n_util::GetStringUTF16(IDS_HAZE_SHIELDS_NAME))
          .SetSubtitle(base::UTF8ToUTF16(web_contents->GetURL().host()))
          .AddParagraph(ui::DialogModelLabel(l10n_util::GetPluralStringFUTF16(
              IDS_HAZE_SHIELDS_BLOCKED_COUNT, helper->blocked_count())))
          .AddCheckbox(kShieldsSiteCheckbox,
                       ui::DialogModelLabel(l10n_util::GetStringUTF16(
                           IDS_HAZE_SHIELDS_SITE_TOGGLE)),
                       ui::DialogModelCheckbox::Params().SetIsChecked(
                           helper->IsBlockingOnForSite()))
          .AddExtraLink(ui::DialogModelLabel::CreateLink(
              IDS_HAZE_SHIELDS_SETTINGS_LINK,
              base::BindRepeating(
                  [](BrowserWindowInterface* browser) {
                    chrome::ShowSettingsSubPage(browser, kShieldsSettingsPage);
                  },
                  browser)))
          .AddOkButton(base::BindOnce(&ShieldsBubbleDelegate::OnOk,
                                      base::Unretained(delegate_ptr)))
          .Build();

  auto bubble = std::make_unique<views::BubbleDialogModelHost>(
      std::move(dialog),
      browser_view->toolbar_button_provider()->GetBubbleAnchor(std::nullopt),
      views::BubbleBorder::TOP_RIGHT);
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(bubble), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

}  // namespace haze::content_blocker
