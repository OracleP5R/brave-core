// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_FEATURES_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_FEATURES_H_

#include "base/feature_list.h"

namespace liquid_glass {
namespace features {

// Kill switch for the whole feature. The user-visible feature stays off until
// brave.liquid_glass.enabled is turned on in brave://settings/appearance.
BASE_DECLARE_FEATURE(kBraveLiquidGlass);

}  // namespace features
}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_FEATURES_H_
