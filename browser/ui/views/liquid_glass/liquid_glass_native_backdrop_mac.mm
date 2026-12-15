// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/views/liquid_glass/liquid_glass_native_backdrop_mac.h"

#import <AppKit/AppKit.h>

#include <memory>

#include "base/memory/raw_ptr.h"
#include "brave/components/liquid_glass/common/native_support.h"
#include "ui/views/cocoa/native_widget_mac_ns_window_host.h"
#include "ui/views/widget/native_widget_mac.h"
#include "ui/views/widget/widget.h"

namespace liquid_glass {
namespace {

bool ShouldReduceTransparency() {
  if (PrefersReducedTransparency()) {
    return true;
  }
  if (@available(macOS 10.12, *)) {
    return NSWorkspace.sharedWorkspace
        .accessibilityDisplayShouldReduceTransparency;
  }
  return false;
}

NSVisualEffectMaterial MaterialFor(const Settings& settings) {
  switch (settings.material) {
    case Material::kMica:
      return NSVisualEffectMaterialUnderWindowBackground;
    case Material::kAcrylic:
      return NSVisualEffectMaterialHUDWindow;
    case Material::kTinted:
      return NSVisualEffectMaterialPopover;
    case Material::kSystem:
      break;
  }
  // NSVisualEffectView exposes discrete materials, not a continuous blur
  // radius. Use the slider to select progressively stronger native materials.
  if (settings.blur >= 70) {
    return NSVisualEffectMaterialHUDWindow;
  }
  if (settings.blur >= 30) {
    return NSVisualEffectMaterialPopover;
  }
  return NSVisualEffectMaterialUnderWindowBackground;
}

}  // namespace

struct LiquidGlassNativeBackdropMac::State {
  __weak NSWindow* window = nil;
  NSVisualEffectView* effect_view = nil;
  raw_ptr<views::NativeWidgetMacNSWindowHost> host = nullptr;
  bool installed = false;
  bool was_opaque = YES;
  NSColor* previous_background_color = nil;
};

LiquidGlassNativeBackdropMac::LiquidGlassNativeBackdropMac(
    views::Widget* widget)
    : state_(std::make_unique<State>()) {
  if (!widget) {
    return;
  }
  auto* native_widget =
      static_cast<views::NativeWidgetMac*>(widget->native_widget_private());
  auto* host = native_widget ? native_widget->GetNSWindowHost() : nullptr;
  state_->host = host;
  // Remote Cocoa (app shim) windows do not expose an in-process NSWindow.
  // Leave them opaque rather than reaching across the mojo bridge.
  state_->window = host ? host->GetInProcessNSWindow() : nil;
}

LiquidGlassNativeBackdropMac::~LiquidGlassNativeBackdropMac() {
  RemoveBackdrop();
}

bool LiquidGlassNativeBackdropMac::IsSupported() const {
  return state_ && state_->window && state_->host;
}

void LiquidGlassNativeBackdropMac::RemoveBackdrop() {
  if (!state_ || !state_->installed) {
    return;
  }
  NSWindow* window = state_->window;
  if (state_->effect_view) {
    [state_->effect_view removeFromSuperview];
    state_->effect_view = nil;
  }
  if (state_->host && window) {
    // Chromium 160's own macOS 26 glass frame may have made the compositor
    // non-opaque before us. Only restore opacity if the window was opaque when
    // our backdrop was installed.
    if (state_->was_opaque) {
      state_->host->SetLayerAndCompositorOpaque(true);
    }
    [window setBackgroundColor:state_->previous_background_color
                                    ?: [NSColor windowBackgroundColor]];
    [window setOpaque:state_->was_opaque];
    [window setViewsNeedDisplay:YES];
  }
  state_->installed = false;
}

void LiquidGlassNativeBackdropMac::Update(const Settings& settings,
                                          bool active,
                                          bool dark_colors) {
  if (!active || !IsSupported() || ShouldReduceTransparency()) {
    RemoveBackdrop();
    return;
  }

  NSWindow* window = state_->window;
  NSView* content_view = [window contentView];
  if (!content_view || !state_->host) {
    return;
  }

  if (!state_->effect_view) {
    NSVisualEffectView* effect_view =
        [[NSVisualEffectView alloc] initWithFrame:content_view.bounds];
    effect_view.wantsLayer = YES;
    effect_view.autoresizingMask =
        NSViewWidthSizable | NSViewHeightSizable;
    effect_view.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    effect_view.state = NSVisualEffectStateFollowsWindowActiveState;
    state_->effect_view = effect_view;
    [content_view addSubview:effect_view
                  positioned:NSWindowBelow
                  relativeTo:nil];
  }

  state_->effect_view.frame = content_view.bounds;
  state_->effect_view.material = MaterialFor(settings);
  state_->effect_view.hidden = settings.blur <= 0;
  state_->effect_view.appearance = [NSAppearance
      appearanceNamed:dark_colors ? NSAppearanceNameVibrantDark
                                  : NSAppearanceNameVibrantLight];

  state_->host->SetLayerAndCompositorOpaque(false);
  [window setOpaque:NO];
  // A fully clear NSWindow background causes continuous AppKit invalidation.
  // An almost-clear color avoids that while remaining visually transparent.
  [window setBackgroundColor:[[NSColor windowBackgroundColor]
                                 colorWithAlphaComponent:0.001]];
  [window setViewsNeedDisplay:YES];
  state_->installed = true;
}

}  // namespace liquid_glass
