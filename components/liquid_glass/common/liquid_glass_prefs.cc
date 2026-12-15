// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/common/liquid_glass_prefs.h"

#include "brave/components/liquid_glass/common/liquid_glass_settings.h"
#include "brave/components/liquid_glass/common/pref_names.h"
#include "components/pref_registry/pref_registry_syncable.h"

namespace liquid_glass {

void RegisterProfilePrefs(user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterBooleanPref(prefs::kEnabled, false);
  registry->RegisterIntegerPref(prefs::kOpacity, kDefaultOpacity);
  registry->RegisterIntegerPref(prefs::kBlur, kDefaultBlur);
  registry->RegisterIntegerPref(prefs::kMaterial,
                                static_cast<int>(Material::kSystem));
  registry->RegisterBooleanPref(prefs::kAutoColorScheme, true);
  registry->RegisterListPref(prefs::kExcludedSites);
}

}  // namespace liquid_glass
