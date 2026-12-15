// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_PREF_NAMES_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_PREF_NAMES_H_

namespace liquid_glass {
namespace prefs {

// Master switch. Off by default: Liquid Glass is an experimental opt-in.
inline constexpr char kEnabled[] = "brave.liquid_glass.enabled";

// Percentage of the tint layer painted over the native backdrop (10-95).
inline constexpr char kOpacity[] = "brave.liquid_glass.opacity";

// Native blur/material intensity (0-100). DWM and NSVisualEffectView do not
// expose a continuous blur radius, so this selects between the available
// native materials; it also drives the in-page glass surface blur.
inline constexpr char kBlur[] = "brave.liquid_glass.blur";

// Material/tint appearance. Values are Material in liquid_glass_settings.h.
inline constexpr char kMaterial[] = "brave.liquid_glass.material";

// Follow the OS light/dark appearance for the tint layer and native material.
inline constexpr char kAutoColorScheme[] =
    "brave.liquid_glass.auto_color_scheme";

// List of host patterns that keep normal, opaque website rendering.
inline constexpr char kExcludedSites[] = "brave.liquid_glass.excluded_sites";

}  // namespace prefs
}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_PREF_NAMES_H_
