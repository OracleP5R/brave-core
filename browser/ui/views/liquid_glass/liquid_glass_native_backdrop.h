// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_H_
#define BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_H_

#include <memory>

#include "brave/components/liquid_glass/common/liquid_glass_settings.h"

namespace views {
class Widget;
}

namespace liquid_glass {

// Per-window native OS backdrop. The implementation never captures desktop
// pixels: DWM/AppKit composites the material behind the transparent client
// area. On platforms without a supported compositor effect this is a no-op.
class LiquidGlassNativeBackdrop {
 public:
  static std::unique_ptr<LiquidGlassNativeBackdrop> Create(
      views::Widget* widget);

  virtual ~LiquidGlassNativeBackdrop();

  // True when this particular window can present a native behind-window
  // material. The controller also checks the process-wide OS/feature gate.
  virtual bool IsSupported() const = 0;

  // `active` is false when the feature is off, the current site is excluded,
  // the OS asks for reduced transparency, or the window is fullscreen.
  // Implementations must restore Chromium's normal opaque window state then.
  virtual void Update(const Settings& settings,
                      bool active,
                      bool dark_colors) = 0;
};

}  // namespace liquid_glass

#endif  // BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_H_
