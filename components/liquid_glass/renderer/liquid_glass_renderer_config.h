// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_RENDERER_LIQUID_GLASS_RENDERER_CONFIG_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_RENDERER_LIQUID_GLASS_RENDERER_CONFIG_H_

#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/no_destructor.h"

namespace liquid_glass {

// Renderer-process singleton. BraveRenderThreadObserver stores the latest
// browser-controlled stylesheet and notifies live frames so toggling a setting
// takes effect without reloading or restarting.
class LiquidGlassRendererConfig {
 public:
  using Subscription = base::CallbackListSubscription;

  static LiquidGlassRendererConfig& Get();

  const std::string& style_sheet() const { return style_sheet_; }
  const std::vector<std::string>& excluded_sites() const {
    return excluded_sites_;
  }
  bool enabled() const { return enabled_; }

  void Set(bool enabled,
           std::string style_sheet,
           std::vector<std::string> excluded_sites);

  Subscription Subscribe(base::RepeatingClosure callback);

 private:
  friend class base::NoDestructor<LiquidGlassRendererConfig>;

  LiquidGlassRendererConfig();
  ~LiquidGlassRendererConfig();

  bool enabled_ = false;
  std::string style_sheet_;
  std::vector<std::string> excluded_sites_;
  base::RepeatingCallbackList<void()> callbacks_;
};

}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_RENDERER_LIQUID_GLASS_RENDERER_CONFIG_H_
