// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop_win.h"

#include <windows.h>

#include <dwmapi.h>

#include "base/logging.h"
#include "base/win/windows_version.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/aura/window.h"
#include "ui/aura/window_tree_host.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/compositor/compositor.h"
#include "ui/views/widget/widget.h"

#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

namespace liquid_glass {
namespace {

// Values from the Windows 11 SDK's DWM_SYSTEMBACKDROP_TYPE. Numeric literals
// keep this buildable with an SDK that predates the Acrylic enum member.
constexpr int kDwmSbtMainWindow = 2;   // Mica
constexpr int kDwmSbtTransientWindow = 3;  // Acrylic

int BackdropTypeFor(const Settings& settings) {
  if (settings.blur <= 0) {
    // Mica is the least blurred native material; keep it rather than removing
    // the backdrop entirely, which would leave an undefined color behind the
    // transparent WebContents.
    return kDwmSbtMainWindow;
  }
  switch (settings.material) {
    case Material::kMica:
      return kDwmSbtMainWindow;
    case Material::kAcrylic:
    case Material::kTinted:
      return kDwmSbtTransientWindow;
    case Material::kSystem:
      // DWM has no continuous blur radius. The slider selects between the two
      // native materials at its upper end; CSS tint opacity handles the rest.
      return settings.blur >= 70 ? kDwmSbtTransientWindow
                                 : kDwmSbtMainWindow;
  }
  return kDwmSbtMainWindow;
}

}  // namespace

LiquidGlassNativeBackdropWin::LiquidGlassNativeBackdropWin(
    views::Widget* widget)
    : widget_(widget) {}

LiquidGlassNativeBackdropWin::~LiquidGlassNativeBackdropWin() = default;

gfx::AcceleratedWidget LiquidGlassNativeBackdropWin::GetHWND() const {
  if (!widget_ || !widget_->GetNativeWindow() ||
      !widget_->GetNativeWindow()->GetHost()) {
    return nullptr;
  }
  return widget_->GetNativeWindow()->GetHost()->GetAcceleratedWidget();
}

bool LiquidGlassNativeBackdropWin::CanApply() const {
  HWND hwnd = GetHWND();
  if (!hwnd || !::IsWindow(hwnd)) {
    return false;
  }
  if (base::win::GetVersion() < base::win::Version::WIN11_22H2) {
    return false;
  }
  // DWM system backdrops require the DirectComposition redirection surface to
  // be disabled. Chromium sets this style via
  // viz::ShouldRemoveRedirectionBitmap on supported configurations.
  const LONG_PTR ex_style = ::GetWindowLongPtr(hwnd, GWL_EXSTYLE);
  if ((ex_style & WS_EX_NOREDIRECTIONBITMAP) == 0) {
    return false;
  }
  return hwnd == ::GetAncestor(hwnd, GA_ROOT);
}

bool LiquidGlassNativeBackdropWin::IsSupported() const {
  return CanApply();
}

void LiquidGlassNativeBackdropWin::SetWindowTransparency(bool transparent) {
  if (last_transparent_ == transparent ||
      (!last_transparent_.has_value() && !transparent)) {
    return;
  }
  aura::Window* window = widget_ ? widget_->GetNativeWindow() : nullptr;
  ui::Compositor* compositor = widget_ ? widget_->GetCompositor() : nullptr;
  if (!window || !compositor || !widget_->GetColorProvider()) {
    return;
  }

  // DesktopNativeWidgetAura normally derives this from the native frame mode.
  // Liquid Glass needs an alpha surface even when Brave uses a custom frame.
  window->SetTransparent(transparent);
  for (const auto& child : window->children()) {
    child->SetTransparent(transparent);
  }
  compositor->SetBackgroundColor(
      transparent
          ? SK_ColorTRANSPARENT
          : widget_->GetColorProvider()->GetColor(ui::kColorFrameActive));
  last_transparent_ = transparent;
}

void LiquidGlassNativeBackdropWin::Update(const Settings& settings,
                                          bool active,
                                          bool dark_colors) {
  HWND hwnd = GetHWND();
  if (!hwnd || !CanApply()) {
    return;
  }

  // Do not rewrite DWM state for windows that never had Liquid Glass enabled.
  if (!active && !last_backdrop_type_.has_value() &&
      !last_dark_mode_.has_value() && !last_transparent_.has_value()) {
    return;
  }

  SetWindowTransparency(active);

  // Restore the upstream Mica backdrop when Liquid Glass is off. DWM will keep
  // showing Mica only where Chromium's client area is transparent; the toolbar,
  // tab strip and other browser controls remain opaque Views.
  const int backdrop =
      active ? BackdropTypeFor(settings) : kDwmSbtMainWindow;
  const bool use_dark_mode =
      active ? dark_colors
             : widget_->GetColorMode() ==
                   ui::ColorProviderKey::ColorMode::kDark;

  if (last_backdrop_type_ != backdrop) {
    // Use an int rather than DWM_SYSTEMBACKDROP_TYPE: older Windows SDKs do not
    // define the enum, while DwmSetWindowAttribute only needs the value.
    int type = backdrop;
    HRESULT hr = ::DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &type,
                                         sizeof(type));
    if (SUCCEEDED(hr)) {
      last_backdrop_type_ = backdrop;
    } else {
      LOG(WARNING) << "Failed to set Liquid Glass DWM backdrop: " << hr;
    }
  }

  if (last_dark_mode_ != use_dark_mode) {
    BOOL dark = use_dark_mode ? TRUE : FALSE;
    HRESULT hr = ::DwmSetWindowAttribute(
        hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    if (SUCCEEDED(hr)) {
      last_dark_mode_ = use_dark_mode;
    } else {
      LOG(WARNING) << "Failed to set Liquid Glass DWM dark mode: " << hr;
    }
  }
}

}  // namespace liquid_glass
