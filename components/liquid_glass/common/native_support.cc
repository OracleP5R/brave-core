// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/common/native_support.h"

#include "base/feature_list.h"
#include "brave/components/liquid_glass/common/liquid_glass_features.h"
#include "build/build_config.h"
#include "ui/native_theme/native_theme.h"

#if BUILDFLAG(IS_WIN)
#include "base/win/windows_version.h"
#endif

namespace liquid_glass {

bool IsNativeBackdropSupported() {
  if (!base::FeatureList::IsEnabled(features::kBraveLiquidGlass)) {
    return false;
  }

#if BUILDFLAG(IS_WIN)
  // DWMWA_SYSTEMBACKDROP_TYPE (Mica/Acrylic) requires Windows 11 22H2. The
  // per-window check in liquid_glass_native_backdrop_win.cc additionally
  // verifies WS_EX_NOREDIRECTIONBITMAP and DWM availability.
  return base::win::GetVersion() >= base::win::Version::WIN11_22H2;
#elif BUILDFLAG(IS_MAC)
  // NSVisualEffectView with behind-window blending is available on every macOS
  // version Brave supports. The per-window helper checks the reduce
  // transparency accessibility setting before installing the view.
  return true;
#else
  // Linux/other: Chromium 160 exposes no public Wayland/X11 blur-behind
  // protocol binding. An ARGB surface alone would show unblurred windows, and
  // a CSS filter is not the desktop. Keep normal rendering instead.
  return false;
#endif
}

bool PrefersReducedTransparency() {
  return ui::NativeTheme::GetInstanceForNativeUi()
      ->prefers_reduced_transparency();
}

bool PrefersDarkColors() {
  return ui::NativeTheme::GetInstanceForNativeUi()->preferred_color_scheme() ==
         ui::NativeTheme::PreferredColorScheme::kDark;
}

}  // namespace liquid_glass
