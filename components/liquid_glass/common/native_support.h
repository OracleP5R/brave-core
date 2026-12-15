// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_NATIVE_SUPPORT_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_NATIVE_SUPPORT_H_

namespace liquid_glass {

// True only when this Chromium build/OS can present a native behind-window
// material. Without it the feature falls back to completely normal rendering
// (no transparent WebContents and no injected stylesheet).
bool IsNativeBackdropSupported();

// OS accessibility preference ("reduce transparency" / Windows transparency
// effects). The renderer additionally guards the injected sheet with
// @media (prefers-reduced-transparency: reduce).
bool PrefersReducedTransparency();

// OS light/dark appearance, used when automatic adaptation is disabled.
bool PrefersDarkColors();

}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_NATIVE_SUPPORT_H_
