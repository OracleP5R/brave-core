// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/common/liquid_glass_features.h"

namespace liquid_glass {
namespace features {

BASE_FEATURE(kBraveLiquidGlass,
             "brave-liquid-glass",
             base::FEATURE_ENABLED_BY_DEFAULT);

}  // namespace features
}  // namespace liquid_glass
