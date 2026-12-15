// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_WIN_H_
#define BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_WIN_H_

#include <optional>

#include "base/memory/raw_ptr.h"
#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop.h"
#include "ui/gfx/native_ui_types.h"

namespace views {
class Widget;
}

namespace liquid_glass {

// Windows 11 DWM system backdrop. Mica (DWMSBT_MAINWINDOW) is a subtle,
// wallpaper-tinted material; Acrylic (DWMSBT_TRANSIENTWINDOW) is the stronger
// blurred behind-window material. Chromium 160 already requests Mica for
// browser windows with WS_EX_NOREDIRECTIONBITMAP, so this class only changes
// the type while Liquid Glass is active and restores Mica when it is not.
class LiquidGlassNativeBackdropWin : public LiquidGlassNativeBackdrop {
 public:
  explicit LiquidGlassNativeBackdropWin(views::Widget* widget);
  ~LiquidGlassNativeBackdropWin() override;

  bool IsSupported() const override;
  void Update(const Settings& settings, bool active, bool dark_colors) override;

 private:
  gfx::AcceleratedWidget GetHWND() const;
  bool CanApply() const;
  void SetWindowTransparency(bool transparent);

  raw_ptr<views::Widget> widget_;
  std::optional<int> last_backdrop_type_;
  std::optional<bool> last_dark_mode_;
  std::optional<bool> last_transparent_;
};

}  // namespace liquid_glass

#endif  // BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_WIN_H_
