// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_MAC_H_
#define BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_MAC_H_

#include <memory>

#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop.h"

namespace views {
class Widget;
}

namespace liquid_glass {

// NSVisualEffectView with NSVisualEffectBlendingModeBehindWindow. AppKit asks
// WindowServer to composite the blurred desktop behind the browser window; no
// screenshot or desktop capture is performed by Brave.
class LiquidGlassNativeBackdropMac : public LiquidGlassNativeBackdrop {
 public:
  explicit LiquidGlassNativeBackdropMac(views::Widget* widget);
  ~LiquidGlassNativeBackdropMac() override;

  bool IsSupported() const override;
  void Update(const Settings& settings, bool active, bool dark_colors) override;

 private:
  // Objective-C state lives in the .mm so this header stays C++-safe.
  struct State;
  void RemoveBackdrop(bool restore_window_state);

  std::unique_ptr<State> state_;
};

}  // namespace liquid_glass

#endif  // BRAVE_BROWSER_UI_VIEWS_LIQUID_GLASS_LIQUID_GLASS_NATIVE_BACKDROP_MAC_H_
