// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_PREFS_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_PREFS_H_

namespace user_prefs {
class PrefRegistrySyncable;
}

namespace liquid_glass {

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry);

}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_COMMON_LIQUID_GLASS_PREFS_H_
