// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/views/liquid_glass/liquid_glass_browser_controller.h"

#include <optional>
#include <set>
#include <utility>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop.h"
#include "brave/components/liquid_glass/common/native_support.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/contents_web_view.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/widget/widget.h"

namespace liquid_glass {

LiquidGlassBrowserController::LiquidGlassBrowserController(
    BrowserView* browser_view,
    PrefService* prefs,
    views::Widget* widget)
    : browser_view_(browser_view),
      prefs_(prefs),
      widget_(widget),
      native_backdrop_(LiquidGlassNativeBackdrop::Create(widget)) {
  pref_change_registrar_.Init(prefs_);
  for (const auto& pref_name : GetPrefNamesForObservation()) {
    pref_change_registrar_.Add(
        pref_name,
        base::BindRepeating(&LiquidGlassBrowserController::OnPreferenceChanged,
                            base::Unretained(this)));
  }
  theme_observation_.Observe(ui::NativeTheme::GetInstanceForNativeUi());
  if (widget_) {
    widget_observation_.Observe(widget_.get());
  }
  Update();
}

LiquidGlassBrowserController::~LiquidGlassBrowserController() {
  RestoreAll();
}

void LiquidGlassBrowserController::OnActiveTabChanged() {
  Update();
}

bool LiquidGlassBrowserController::IsNativeBackdropSupportedForTesting() const {
  return native_backdrop_ && native_backdrop_->IsSupported() &&
         IsNativeBackdropSupported();
}

void LiquidGlassBrowserController::Update() {
  if (updating_) {
    return;
  }
  base::AutoReset<bool> updating(&updating_, true);

  if (!browser_view_ || !prefs_ || !widget_ || !native_backdrop_) {
    return;
  }

  // A destroyed WebContents can be replaced at the same address before its
  // deferred cleanup runs. Drop stale observers before keying new ones.
  EraseDestroyedObservers();

  settings_ = LoadSettings(*prefs_);
  const bool native_supported =
      IsNativeBackdropSupported() && native_backdrop_->IsSupported();
  const bool reduced_transparency = PrefersReducedTransparency();
  const bool fullscreen = widget_->IsFullscreen();
  // The native material follows the OS only with auto adaptation; otherwise it
  // matches the stylesheet's fixed light tint.
  const bool dark_colors =
      settings_.auto_color_scheme && PrefersDarkColors();

  std::set<content::WebContents*> visible_contents;
  bool any_active = false;
  for (ContentsWebView* view : browser_view_->GetAllVisibleContentsWebViews()) {
    content::WebContents* web_contents = view->web_contents();
    if (!web_contents) {
      view->SetBackgroundVisible(true);
      continue;
    }
    visible_contents.insert(web_contents);

    auto& observer = tab_observers_[web_contents];
    if (!observer) {
      observer = std::make_unique<TabObserver>(web_contents, this);
    }
    const GURL url = observer->pending_url().is_valid()
                         ? observer->pending_url()
                         : web_contents->GetLastCommittedURL();
    const bool active =
        ShouldApplyEffect(settings_, url, native_supported,
                           reduced_transparency, fullscreen);

    // Hide the solid-color ContentsWebView layer and ask the renderer widget
    // for an alpha surface. Both are restored when the effect is off.
    view->SetBackgroundVisible(!active);
    observer->SetTransparent(active);
    any_active |= active;
  }

  for (auto it = tab_observers_.begin(); it != tab_observers_.end();) {
    if (visible_contents.find(it->first) == visible_contents.end()) {
      it->second->Reset();
      it = tab_observers_.erase(it);
    } else {
      ++it;
    }
  }

  active_ = any_active;
  native_backdrop_->Update(settings_, any_active, dark_colors);
}

void LiquidGlassBrowserController::OnPreferenceChanged() {
  Update();
}

void LiquidGlassBrowserController::OnNativeThemeUpdated(ui::NativeTheme*) {
  Update();
}

void LiquidGlassBrowserController::OnWidgetBoundsChanged(
    views::Widget*,
    const gfx::Rect&) {
  Update();
}

void LiquidGlassBrowserController::OnWidgetShowStateChanged(views::Widget*) {
  Update();
}

void LiquidGlassBrowserController::OnWidgetThemeChanged(views::Widget*) {
  Update();
}

void LiquidGlassBrowserController::OnWidgetDestroying(views::Widget*) {
  RestoreAll();
  widget_observation_.Reset();
  widget_ = nullptr;
  native_backdrop_.reset();
}

void LiquidGlassBrowserController::OnWebContentsDestroyed() {
  EraseDestroyedObservers();
}

void LiquidGlassBrowserController::EraseDestroyedObservers() {
  // `WebContentsDestroyed()` is followed by ResetWebContents(), which clears
  // the observer's pointer. Erase only by that state, never by raw address: a
  // new WebContents may reuse the address before this task runs.
  for (auto it = tab_observers_.begin(); it != tab_observers_.end();) {
    if (it->second->web_contents_destroyed()) {
      it = tab_observers_.erase(it);
    } else {
      ++it;
    }
  }
}

void LiquidGlassBrowserController::RestoreAll() {
  if (browser_view_ && widget_) {
    for (ContentsWebView* view :
         browser_view_->GetAllVisibleContentsWebViews()) {
      view->SetBackgroundVisible(true);
    }
  }
  for (auto& entry : tab_observers_) {
    entry.second->Reset();
  }
  tab_observers_.clear();
  if (native_backdrop_) {
    Settings disabled;
    native_backdrop_->Update(disabled, false, false);
  }
  active_ = false;
}

LiquidGlassBrowserController::TabObserver::TabObserver(
    content::WebContents* web_contents,
    LiquidGlassBrowserController* controller)
    : content::WebContentsObserver(web_contents), controller_(controller) {}

LiquidGlassBrowserController::TabObserver::~TabObserver() {
  Reset();
}

void LiquidGlassBrowserController::TabObserver::SetTransparent(
    bool transparent) {
  if (transparent_ == transparent) {
    return;
  }
  if (!web_contents()) {
    transparent_ = transparent;
    return;
  }
  if (transparent) {
    web_contents()->SetPageBaseBackgroundColor(SK_ColorTRANSPARENT);
  } else {
    web_contents()->SetPageBaseBackgroundColor(std::nullopt);
  }
  transparent_ = transparent;
}

void LiquidGlassBrowserController::TabObserver::Reset() {
  SetTransparent(false);
  pending_url_ = GURL();
  transparent_ = false;
}

void LiquidGlassBrowserController::TabObserver::ReadyToCommitNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->IsInPrimaryMainFrame()) {
    // Apply before the new document paints, avoiding an opaque flash.
    pending_url_ = navigation_handle->GetURL();
    if (controller_) {
      controller_->Update();
    }
  }
}

void LiquidGlassBrowserController::TabObserver::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->IsInPrimaryMainFrame() &&
      navigation_handle->HasCommitted()) {
    pending_url_ = GURL();
    if (controller_) {
      controller_->Update();
    }
  }
}

void LiquidGlassBrowserController::TabObserver::WebContentsDestroyed() {
  pending_url_ = GURL();
  // The WebContents is already being destroyed; don't call back into it from
  // the observer's destructor. Erase after the notification unwinds.
  transparent_ = false;
  if (controller_) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&LiquidGlassBrowserController::OnWebContentsDestroyed,
                       controller_->weak_factory_.GetWeakPtr()));
  }
}

}  // namespace liquid_glass
