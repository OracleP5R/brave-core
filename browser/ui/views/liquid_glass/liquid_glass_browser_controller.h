// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_BROWSER_CONTROLLER_H_
#define BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_BROWSER_CONTROLLER_H_

#include <map>
#include <memory>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "brave/components/liquid_glass/common/liquid_glass_settings.h"
#include "components/prefs/pref_change_registrar.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/native_theme/native_theme_observer.h"
#include "ui/views/widget/widget_observer.h"
#include "url/gurl.h"

class BrowserView;
class PrefService;

namespace content {
class NavigationHandle;
class WebContents;
}  // namespace content

namespace views {
class Widget;
}

namespace liquid_glass {

class LiquidGlassNativeBackdrop;

// Per-browser-window coordinator. It observes profile prefs, OS theme and
// window state, and keeps each visible ContentsWebView and WebContents in sync
// with the active tab. Website CSS is injected renderer-side; this class only
// controls the browser-side alpha surface and the native window material.
class LiquidGlassBrowserController : public ui::NativeThemeObserver,
                                    public views::WidgetObserver {
 public:
  LiquidGlassBrowserController(BrowserView* browser_view,
                                PrefService* prefs,
                                views::Widget* widget);
  ~LiquidGlassBrowserController() override;

  LiquidGlassBrowserController(const LiquidGlassBrowserController&) = delete;
  LiquidGlassBrowserController& operator=(
      const LiquidGlassBrowserController&) = delete;

  // Called when the active tab changes, to resync transparent surfaces.
  void OnActiveTabChanged();

  // Recomputes the effect for all visible tabs and this window.
  void Update();

  // Test accessors for browser tests.
  bool IsActiveForTesting() const { return active_; }
  bool IsNativeBackdropSupportedForTesting() const;

 private:
  class TabObserver : public content::WebContentsObserver {
   public:
    TabObserver(content::WebContents* web_contents,
                LiquidGlassBrowserController* controller);
    ~TabObserver() override;

    const GURL& pending_url() const { return pending_url_; }
    bool transparent() const { return transparent_; }
    bool web_contents_destroyed() const { return !web_contents(); }
    void SetTransparent(bool transparent);
    void Reset();

    // content::WebContentsObserver:
    void ReadyToCommitNavigation(
        content::NavigationHandle* navigation_handle) override;
    void DidFinishNavigation(
        content::NavigationHandle* navigation_handle) override;
    void WebContentsDestroyed() override;

   private:
    raw_ptr<LiquidGlassBrowserController> controller_;
    GURL pending_url_;
    bool transparent_ = false;
  };

  // ui::NativeThemeObserver:
  void OnNativeThemeUpdated(ui::NativeTheme* observed_theme) override;

  // views::WidgetObserver:
  void OnWidgetBoundsChanged(views::Widget* widget,
                              const gfx::Rect& new_bounds) override;
  void OnWidgetShowStateChanged(views::Widget* widget) override;
  void OnWidgetThemeChanged(views::Widget* widget) override;
  void OnWidgetDestroying(views::Widget* widget) override;

  void OnPreferenceChanged();
  void OnWebContentsDestroyed(content::WebContents* web_contents);
  void RestoreAll();

  raw_ptr<BrowserView> browser_view_;
  raw_ptr<PrefService> prefs_;
  raw_ptr<views::Widget> widget_;
  PrefChangeRegistrar pref_change_registrar_;
  base::ScopedObservation<ui::NativeTheme, ui::NativeThemeObserver>
      theme_observation_{this};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  std::unique_ptr<LiquidGlassNativeBackdrop> native_backdrop_;
  std::map<content::WebContents*, std::unique_ptr<TabObserver>> tab_observers_;
  Settings settings_;
  bool active_ = false;
  bool updating_ = false;

  base::WeakPtrFactory<LiquidGlassBrowserController> weak_factory_{this};
};

}  // namespace liquid_glass

#endif  // BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_BROWSER_CONTROLLER_H_
