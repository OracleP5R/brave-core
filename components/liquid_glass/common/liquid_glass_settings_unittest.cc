// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/common/liquid_glass_settings.h"

#include <string>
#include <vector>

#include "base/test/scoped_feature_list.h"
#include "base/values.h"
#include "brave/components/liquid_glass/common/liquid_glass_features.h"
#include "brave/components/liquid_glass/common/liquid_glass_prefs.h"
#include "brave/components/liquid_glass/common/pref_names.h"
#include "components/sync_preferences/testing_pref_service_syncable.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace liquid_glass {

class LiquidGlassSettingsTest : public testing::Test {
 public:
  LiquidGlassSettingsTest() {
    RegisterProfilePrefs(pref_service_.registry());
  }

 protected:
  sync_preferences::TestingPrefServiceSyncable pref_service_;
};

TEST_F(LiquidGlassSettingsTest, RegistrationAndDefaults) {
  const Settings settings = LoadSettings(pref_service_);
  EXPECT_FALSE(settings.enabled);
  EXPECT_EQ(kDefaultOpacity, settings.opacity);
  EXPECT_EQ(kDefaultBlur, settings.blur);
  EXPECT_EQ(Material::kSystem, settings.material);
  EXPECT_TRUE(settings.auto_color_scheme);
  EXPECT_TRUE(settings.excluded_sites.empty());
}

TEST_F(LiquidGlassSettingsTest, PersistenceAndClamping) {
  pref_service_.SetBoolean(prefs::kEnabled, true);
  pref_service_.SetInteger(prefs::kOpacity, 999);
  pref_service_.SetInteger(prefs::kBlur, -40);
  pref_service_.SetInteger(prefs::kMaterial, 42);
  pref_service_.SetBoolean(prefs::kAutoColorScheme, false);

  base::ListValue sites;
  sites.Append("example.com");
  sites.Append("*.brave.com");
  pref_service_.SetUserPrefValue(prefs::kExcludedSites,
                                 base::Value(std::move(sites)));

  const Settings settings = LoadSettings(pref_service_);
  EXPECT_TRUE(settings.enabled);
  EXPECT_EQ(kMaxOpacity, settings.opacity);
  EXPECT_EQ(kMinBlur, settings.blur);
  EXPECT_EQ(Material::kMaxValue, settings.material);
  EXPECT_FALSE(settings.auto_color_scheme);
  ASSERT_EQ(2u, settings.excluded_sites.size());
  EXPECT_EQ("example.com", settings.excluded_sites[0]);
  EXPECT_EQ("*.brave.com", settings.excluded_sites[1]);
}

TEST_F(LiquidGlassSettingsTest, PrefNamesForObservation) {
  const std::vector<std::string> names = GetPrefNamesForObservation();
  EXPECT_EQ(6u, names.size());
  for (const auto& name : names) {
    EXPECT_TRUE(pref_service_.FindPreference(name))
        << "Unregistered pref: " << name;
  }
}

TEST_F(LiquidGlassSettingsTest, NormalizeSitePattern) {
  EXPECT_EQ("example.com", NormalizeSitePattern(" Example.COM "));
  EXPECT_EQ("example.com", NormalizeSitePattern("https://example.com/a/b"));
  EXPECT_EQ("example.com", NormalizeSitePattern("*.example.com"));
  EXPECT_EQ("example.com", NormalizeSitePattern("[*.]example.com"));
  EXPECT_EQ("example.com", NormalizeSitePattern("example.com:8080/path"));
  EXPECT_EQ("example.com", NormalizeSitePattern("https://example.com/a b"));
  EXPECT_EQ("example.com", NormalizeSitePattern("example%2ecom"));
  EXPECT_TRUE(NormalizeSitePattern("   ").empty());
  EXPECT_TRUE(NormalizeSitePattern("not a host!").empty());
  EXPECT_TRUE(NormalizeSitePattern("https://not a host!").empty());
  EXPECT_TRUE(NormalizeSitePattern("not%20ahost!").empty());
}

TEST_F(LiquidGlassSettingsTest, Exclusions) {
  const std::vector<std::string> patterns = {"example.com", "*.brave.com"};
  EXPECT_TRUE(IsExcluded(GURL("https://example.com/"), patterns));
  EXPECT_TRUE(IsExcluded(GURL("https://www.example.com/page"), patterns));
  EXPECT_TRUE(IsExcluded(GURL("https://foo.brave.com"), patterns));
  EXPECT_FALSE(IsExcluded(GURL("https://notexample.com"), patterns));
  EXPECT_FALSE(IsExcluded(GURL("https://example.org"), patterns));
  // Internal surfaces are never glass, regardless of the exclusion list.
  EXPECT_TRUE(IsExcluded(GURL("brave://settings/appearance"), {}));
  EXPECT_TRUE(IsExcluded(GURL("chrome://newtab"), {}));
  EXPECT_TRUE(IsExcluded(GURL("about:blank"), {}));
  EXPECT_TRUE(IsExcluded(GURL("data:text/html,hi"), {}));
  EXPECT_TRUE(IsExcluded(GURL("file:///tmp/index.html"), {}));
}

TEST_F(LiquidGlassSettingsTest, ShouldApplyEffect) {
  base::test::ScopedFeatureList feature_list;
  feature_list.InitAndEnableFeature(features::kBraveLiquidGlass);

  Settings settings;
  settings.enabled = true;
  const GURL url("https://example.com/");
  EXPECT_TRUE(ShouldApplyEffect(settings, url, true, false, false));
  EXPECT_FALSE(ShouldApplyEffect(settings, url, false, false, false));
  EXPECT_FALSE(ShouldApplyEffect(settings, url, true, true, false));
  EXPECT_FALSE(ShouldApplyEffect(settings, url, true, false, true));
  EXPECT_FALSE(ShouldApplyEffect(settings, GURL("brave://settings"), true,
                                 false, false));

  settings.excluded_sites = {"example.com"};
  EXPECT_FALSE(ShouldApplyEffect(settings, url, true, false, false));

  settings.excluded_sites.clear();
  settings.enabled = false;
  EXPECT_FALSE(ShouldApplyEffect(settings, url, true, false, false));

  feature_list.Reset();
  feature_list.InitAndDisableFeature(features::kBraveLiquidGlass);
  settings.enabled = true;
  EXPECT_FALSE(ShouldApplyEffect(settings, url, true, false, false));
}

TEST_F(LiquidGlassSettingsTest, StyleSheet) {
  Settings settings;
  EXPECT_TRUE(BuildStyleSheet(settings, false).empty());

  settings.enabled = true;
  settings.opacity = 60;
  const std::string adaptive = BuildStyleSheet(settings, false);
  EXPECT_NE(std::string::npos,
            adaptive.find("(prefers-color-scheme: light)"));
  EXPECT_NE(std::string::npos,
            adaptive.find("(prefers-color-scheme: dark)"));
  EXPECT_NE(std::string::npos, adaptive.find("prefers-reduced-transparency"));
  EXPECT_NE(std::string::npos, adaptive.find("forced-colors"));
  EXPECT_NE(std::string::npos, adaptive.find("background-color: transparent"));
  EXPECT_NE(std::string::npos, adaptive.find("backdrop-filter"));
  // Media, interactive components and cards must never be made transparent.
  EXPECT_EQ(std::string::npos, adaptive.find("canvas {"));
  EXPECT_EQ(std::string::npos, adaptive.find("video {"));
  EXPECT_EQ(std::string::npos, adaptive.find("button {"));
  EXPECT_NE(std::string::npos, adaptive.find("[role=\"dialog\"]"));

  settings.auto_color_scheme = false;
  const std::string fixed = BuildStyleSheet(settings, false);
  EXPECT_EQ(std::string::npos, fixed.find("prefers-color-scheme"));
  EXPECT_NE(std::string::npos,
            fixed.find("@media screen and (forced-colors: none)"));

  settings.excluded_sites = {"example.com"};
  const std::string with_sites = BuildStyleSheet(settings, false);
  // Pref strings never become part of the stylesheet.
  EXPECT_EQ(std::string::npos, with_sites.find("example.com"));
  EXPECT_EQ(fixed, with_sites);

  settings.material = Material::kAcrylic;
  EXPECT_NE(fixed, BuildStyleSheet(settings, false));

  // Numeric prefs are clamped and mapped to CSS values; strings never leak in.
  settings.excluded_sites.clear();
  settings.opacity = 10;
  settings.blur = 0;
  const std::string clear = BuildStyleSheet(settings, false);
  settings.opacity = 95;
  settings.blur = 100;
  const std::string solid = BuildStyleSheet(settings, false);
  EXPECT_NE(clear, solid);
  EXPECT_NE(std::string::npos, solid.find("blur(25px)"));
  EXPECT_NE(std::string::npos, solid.find("0.855"));
  EXPECT_NE(std::string::npos, clear.find("0.090"));
}

}  // namespace liquid_glass
