// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_SETTINGS_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_SETTINGS_H_

#include <string>
#include <string_view>
#include <vector>

#include "url/gurl.h"

class PrefService;

namespace liquid_glass {

inline constexpr int kMinOpacity = 10;
inline constexpr int kMaxOpacity = 95;
inline constexpr int kDefaultOpacity = 60;
inline constexpr int kMinBlur = 0;
inline constexpr int kMaxBlur = 100;
inline constexpr int kDefaultBlur = 50;

// Keep in sync with the values in brave_appearance_page/liquid_glass.ts.
enum class Material {
  kSystem = 0,   // Platform default (Mica on Windows, regular glass on macOS).
  kMica = 1,     // Subtle wallpaper-tinted material.
  kAcrylic = 2,  // Stronger blurred behind-window material.
  kTinted = 3,   // Neutral material with a cool tint.
  kMaxValue = kTinted,
};

struct Settings {
  bool enabled = false;
  int opacity = kDefaultOpacity;
  int blur = kDefaultBlur;
  Material material = Material::kSystem;
  bool auto_color_scheme = true;
  std::vector<std::string> excluded_sites;
};

// Reads and clamps the profile preferences. Clamping matters because prefs are
// written by settings_private and can also be set by enterprise policy/tests.
Settings LoadSettings(const PrefService& prefs);

// Returns all liquid glass pref names, for pref change observers.
std::vector<std::string> GetPrefNamesForObservation();

// Normalizes user input such as "https://example.com/path", "*.example.com" or
// "[*.]example.com" to a bare, lowercase host. Returns an empty string when the
// input cannot be interpreted as a host.
std::string NormalizeSitePattern(std::string_view input);

// A pattern matches the host itself and all of its subdomains. Non-http(s)
// URLs are always excluded: WebUI, error pages, PDF viewers, view-source and
// other internal surfaces must keep their normal opaque rendering.
bool IsExcluded(const GURL& url, const std::vector<std::string>& patterns);

// True when the effect should be active for `url` in a given window.
bool ShouldApplyEffect(const Settings& settings,
                       const GURL& url,
                       bool native_supported,
                       bool reduced_transparency,
                       bool fullscreen);

// Builds the Blink user-origin stylesheet. `dark_colors` is only used when the
// user disabled automatic light/dark adaptation; with adaptation enabled the
// sheet uses prefers-color-scheme media queries instead. Opacity and blur are
// clamped and mapped to numeric CSS values. Only numeric values and fixed
// color literals end up in the CSS - never pref strings - so site content
// cannot inject rules through a preference.
std::string BuildStyleSheet(const Settings& settings, bool dark_colors);

}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_SETTINGS_H_
