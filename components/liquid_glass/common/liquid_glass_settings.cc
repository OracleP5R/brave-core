// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/common/liquid_glass_settings.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "base/feature_list.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/values.h"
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
  // Higher opacity means a thicker tint over the native backdrop. The tint is
  // deliberately not fully opaque even at the maximum, so the OS material
  // remains visible.
  const double alpha =
      std::clamp(opacity, kMinOpacity, kMaxOpacity) / 100.0 * 0.9;
  return base::StringPrintf("rgba(%d, %d, %d, %.3f)", tint.r, tint.g, tint.b,
                            alpha);
}

// The sheet is injected at document start with WebCssOrigin::kUser, so
// !important user rules win over author rules. The selector list is kept
// deliberately small: the canvas (html/body) plus a few well-known full-page
// wrappers. Interactive components, media, dialogs and cards are never
// targeted. No JavaScript, DOM walking or MutationObserver is involved, so
// dynamically generated content is covered by the cascade for free.
constexpr char kSheetTemplate[] = R"CSS(
@media %s {
  html {
    background-color: %s !important;
    backdrop-filter: blur(%dpx) saturate(140%%) !important;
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

// Keep all guards in one media condition: nested @media inside a
// prefers-color-scheme block is easy to get wrong, and `not (feature)` is less
// widely supported than the explicit `none` / `no-preference` values.
constexpr std::string_view kGuardedMedia =
    "screen and (forced-colors: none) and "
    "(prefers-reduced-transparency: no-preference)";
constexpr std::string_view kLightMedia =
    "screen and (prefers-color-scheme: light) and (forced-colors: none) and "
    "(prefers-reduced-transparency: no-preference)";
constexpr std::string_view kDarkMedia =
    "screen and (prefers-color-scheme: dark) and (forced-colors: none) and "
    "(prefers-reduced-transparency: no-preference)";

std::string SheetForTint(std::string_view media_condition,
                         const std::string& tint,
                         int blur_px) {
  const std::string media(media_condition);
  return base::StringPrintf(kSheetTemplate, media.c_str(), tint.c_str(),
                            blur_px);
}

// GURL can re-escape whitespace and other forbidden host characters when its
// disallow-space feature is off, while URL rejects them outright. A host that
// still contains an escape is not a hostname the Settings UI can produce.
std::string HostFromGURL(const GURL& url) {
  if (!url.is_valid()) {
    return {};
  }
  std::string host = url.GetHost();
  if (host.find('%') != std::string::npos) {
    return {};
  }
  return host;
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

  // GURL may percent-encode spaces in the host when its disallow-space feature
  // is off. Reject whitespace in the authority explicitly so the result matches
  // the URL hostname parsing used by the Settings UI.
  if (const size_t scheme_end = pattern.find("://");
      scheme_end != std::string::npos) {
    const size_t authority_start = scheme_end + 3;
    const size_t authority_end =
        pattern.find_first_of("/?#", authority_start);
    std::string_view authority = std::string_view(pattern)
                                     .substr(authority_start,
                                             authority_end == std::string::npos
                                                 ? std::string_view::npos
                                                 : authority_end -
                                                       authority_start);
    if (std::any_of(authority.begin(), authority.end(), [](char c) {
          return base::IsAsciiWhitespace(c);
        })) {
      return {};
    }
    GURL url(pattern);
    return HostFromGURL(url);
  }

  pattern = pattern.substr(0, pattern.find_first_of("/?#"));
  if (std::any_of(pattern.begin(), pattern.end(), [](char c) {
        return base::IsAsciiWhitespace(c);
      })) {
    return {};
  }
  if (base::StartsWith(pattern, "[*.]")) {
    pattern.erase(0, 4);
  } else if (base::StartsWith(pattern, "*.")) {
    pattern.erase(0, 2);
  }

  // GURL normalizes the host and strips a port if one was supplied.
  GURL url("https://" + pattern);
  return HostFromGURL(url);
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

  const int opacity =
      std::clamp(settings.opacity, kMinOpacity, kMaxOpacity);
  const int blur_px =
      std::clamp(settings.blur, kMinBlur, kMaxBlur) / 4;

  if (settings.auto_color_scheme) {
    return SheetForTint(kLightMedia,
                        TintColor(settings.material, false, opacity),
                        blur_px) +
           SheetForTint(kDarkMedia,
                        TintColor(settings.material, true, opacity),
                        blur_px);
  }
  return SheetForTint(kGuardedMedia,
                     TintColor(settings.material, dark_colors, opacity),
                     blur_px);
}

}  // namespace liquid_glass
