// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/common/liquid_glass_settings.h"

#include <algorithm>
#include <string_view>

#include "base/feature_list.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "base/strings/stringprintf.h"
#include "brave/components/liquid_glass/common/liquid_glass_features.h"
#include "brave/components/liquid_glass/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "url/gurl.h"

namespace liquid_glass {
namespace {

struct Tint {
  int r;
  int g;
  int b;
};

Tint TintForMaterial(Material material, bool dark_colors) {
  if (dark_colors) {
    switch (material) {
      case Material::kAcrylic:
        return {24, 28, 44};
      case Material::kTinted:
        return {30, 26, 48};
      case Material::kMica:
      case Material::kSystem:
        return {18, 20, 26};
    }
  }
  switch (material) {
    case Material::kAcrylic:
      return {228, 238, 252};
    case Material::kTinted:
      return {226, 232, 255};
    case Material::kMica:
    case Material::kSystem:
      return {246, 248, 252};
  }
  return {246, 248, 252};
}

std::string TintColor(Material material, bool dark_colors, int opacity) {
  const Tint tint = TintForMaterial(material, dark_colors);
  // Higher opacity means a thinner tint over the native backdrop. The tint is
  // deliberately subtle: the OS material provides the color and the blur.
  const double alpha = (100 - opacity) / 100.0 * 0.65;
  return base::StringPrintf("rgba(%d, %d, %d, %.3f)", tint.r, tint.g, tint.b,
                            alpha);
}

// The sheet is injected at document start with WebCssOrigin::kUser, so
// !important user rules win over author rules. The selector list is kept
// deliberately small: the canvas (html/body) plus a few well-known full-page
// wrappers. Interactive components, media, dialogs and cards are never
// targeted. No JavaScript, DOM walking or MutationObserver is involved, so
// dynamically generated content is covered by the cascade for free.
constexpr std::string_view kSheetTemplate = R"CSS(
@media screen and (not (forced-colors: active)) and
       (not (prefers-reduced-transparency: reduce)) {
  html {
    background-color: %s !important;
  }
  :where(body) {
    background-color: transparent !important;
  }
  :where(body > :is(div, main, section, article),
         #root, #app, #__next,
         #root > div, #app > div, #__next > div):not(:is(
             header, footer, nav, aside, dialog, form,
             [role="dialog"], [role="menu"], [role="navigation"],
             [role="banner"], [role="contentinfo"], [aria-modal="true"],
             [data-brave-no-glass], .card, .modal, .dialog, .menu,
             .popup, .dropdown)) {
    background-color: transparent !important;
  }
}
)CSS";

std::string SheetForTint(const std::string& tint) {
  return base::StringPrintf(std::string(kSheetTemplate).c_str(), tint.c_str());
}

}  // namespace

Settings LoadSettings(const PrefService& pref_service) {
  Settings settings;
  settings.enabled = pref_service.GetBoolean(prefs::kEnabled);
  settings.opacity =
      std::clamp(pref_service.GetInteger(prefs::kOpacity), kMinOpacity,
                 kMaxOpacity);
  settings.blur =
      std::clamp(pref_service.GetInteger(prefs::kBlur), kMinBlur, kMaxBlur);
  settings.material = static_cast<Material>(std::clamp(
      pref_service.GetInteger(prefs::kMaterial), 0,
      static_cast<int>(Material::kMaxValue)));
  settings.auto_color_scheme =
      pref_service.GetBoolean(prefs::kAutoColorScheme);

  const base::ListValue& patterns =
      pref_service.GetList(prefs::kExcludedSites);
  settings.excluded_sites.reserve(patterns.size());
  for (const auto& value : patterns) {
    if (value.is_string()) {
      settings.excluded_sites.push_back(value.GetString());
    }
  }
  return settings;
}

std::vector<std::string> GetPrefNamesForObservation() {
  return {prefs::kEnabled,     prefs::kOpacity,        prefs::kBlur,
          prefs::kMaterial,    prefs::kAutoColorScheme, prefs::kExcludedSites};
}

std::string NormalizeSitePattern(std::string_view input) {
  std::string pattern = std::string(
      base::TrimWhitespaceASCII(input, base::TRIM_ALL));
  pattern = base::ToLowerASCII(pattern);
  if (pattern.empty()) {
    return {};
  }

  if (pattern.find("://") != std::string::npos) {
    GURL url(pattern);
    return url.is_valid() ? url.host() : std::string();
  }

  pattern = pattern.substr(0, pattern.find_first_of("/?#"));
  if (base::StartsWith(pattern, "[*.]")) {
    pattern.erase(0, 4);
  } else if (base::StartsWith(pattern, "*.")) {
    pattern.erase(0, 2);
  }

  // GURL normalizes the host and strips a port if one was supplied.
  GURL url("https://" + pattern);
  return url.is_valid() ? url.host() : std::string();
}

bool IsExcluded(const GURL& url, const std::vector<std::string>& patterns) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return true;
  }

  const std::string host = base::ToLowerASCII(url.host());
  for (const auto& raw_pattern : patterns) {
    const std::string pattern = NormalizeSitePattern(raw_pattern);
    if (pattern.empty()) {
      continue;
    }
    if (host == pattern ||
        (host.size() > pattern.size() &&
         base::EndsWith(host, "." + pattern))) {
      return true;
    }
  }
  return false;
}

bool ShouldApplyEffect(const Settings& settings,
                       const GURL& url,
                       bool native_supported,
                       bool reduced_transparency,
                       bool fullscreen) {
  return settings.enabled &&
         base::FeatureList::IsEnabled(features::kBraveLiquidGlass) &&
         native_supported && !reduced_transparency && !fullscreen &&
         !IsExcluded(url, settings.excluded_sites);
}

std::string BuildStyleSheet(const Settings& settings, bool dark_colors) {
  if (!settings.enabled) {
    return {};
  }

  const std::string tint =
      TintColor(settings.material, dark_colors, settings.opacity);
  if (settings.auto_color_scheme) {
    const std::string light_tint =
        TintColor(settings.material, /*dark_colors=*/false, settings.opacity);
    const std::string dark_tint =
        TintColor(settings.material, /*dark_colors=*/true, settings.opacity);
    return base::StringPrintf(
        "@media screen and (prefers-color-scheme: light) { %s }\n"
        "@media screen and (prefers-color-scheme: dark) { %s }\n",
        SheetForTint(light_tint).c_str(), SheetForTint(dark_tint).c_str());
  }
  return SheetForTint(tint);
}

}  // namespace liquid_glass
