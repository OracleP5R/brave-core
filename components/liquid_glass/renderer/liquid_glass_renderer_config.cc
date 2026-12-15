// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/renderer/liquid_glass_renderer_config.h"

#include <utility>

#include "base/no_destructor.h"

namespace liquid_glass {

LiquidGlassRendererConfig::LiquidGlassRendererConfig() = default;
LiquidGlassRendererConfig::~LiquidGlassRendererConfig() = default;

// static
LiquidGlassRendererConfig& LiquidGlassRendererConfig::Get() {
  static base::NoDestructor<LiquidGlassRendererConfig> config;
  return *config;
}

void LiquidGlassRendererConfig::Set(
    bool enabled,
    std::string style_sheet,
    std::vector<std::string> excluded_sites) {
  if (enabled_ == enabled && style_sheet_ == style_sheet &&
      excluded_sites_ == excluded_sites) {
    return;
  }
  enabled_ = enabled;
  style_sheet_ = std::move(style_sheet);
  excluded_sites_ = std::move(excluded_sites);
  callbacks_.Notify();
}

LiquidGlassRendererConfig::Subscription LiquidGlassRendererConfig::Subscribe(
    base::RepeatingClosure callback) {
  return callbacks_.Add(std::move(callback));
}

}  // namespace liquid_glass
