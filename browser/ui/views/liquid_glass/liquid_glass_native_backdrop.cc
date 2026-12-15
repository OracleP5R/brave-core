// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop.h"

#include <memory>
#include <utility>

#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop_win.h"
#elif BUILDFLAG(IS_MAC)
#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop_mac.h"
#endif

namespace liquid_glass {
namespace {

// Linux/ChromeOS and other platforms: Chromium 160 exposes no public
// Wayland/X11 behind-window blur protocol binding. An ARGB window alone would
// show unblurred windows, and CSS backdrop-filter cannot blur the desktop, so
// keep normal opaque website rendering instead of faking the effect.
class NoOpNativeBackdrop : public LiquidGlassNativeBackdrop {
 public:
  bool IsSupported() const override { return false; }
  void Update(const Settings&, bool, bool) override {}
};

}  // namespace

LiquidGlassNativeBackdrop::~LiquidGlassNativeBackdrop() = default;

// static
std::unique_ptr<LiquidGlassNativeBackdrop> LiquidGlassNativeBackdrop::Create(
    views::Widget* widget) {
#if BUILDFLAG(IS_WIN)
  return std::make_unique<LiquidGlassNativeBackdropWin>(widget);
#elif BUILDFLAG(IS_MAC)
  return std::make_unique<LiquidGlassNativeBackdropMac>(widget);
#else
  return std::make_unique<NoOpNativeBackdrop>();
#endif
}

}  // namespace liquid_glass
