/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "base/files/file_path.h"
#include "base/values.h"
#include "brave/browser/ui/bookmark/bookmark_helper.h"
#include "brave/components/constants/pref_names.h"
#include "brave/components/liquid_glass/common/liquid_glass_settings.h"
#include "brave/components/liquid_glass/common/pref_names.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/prefs/browser_prefs.h"
#include "chrome/browser/profiles/chrome_browser_main_extra_parts_profiles.h"
#include "chrome/browser/profiles/pref_service_builder_utils.h"
#include "chrome/common/pref_names.h"
#include "components/bookmarks/common/bookmark_bar_visibility_state.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/sync_preferences/testing_pref_service_syncable.h"
#include "content/public/test/browser_task_environment.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

class BraveBrowserPrefsTest : public testing::Test {
 protected:
  BraveBrowserPrefsTest() {
    // Some migration code relies on prefs registered by keyed service
    // factories, so build them before registering profile prefs. Mirrors
    // upstream chrome/browser/prefs/browser_prefs_unittest.cc.
    ChromeBrowserMainExtraPartsProfiles::
        EnsureBrowserContextKeyedServiceFactoriesBuilt();
    RegisterProfilePrefs(/*is_signin_profile=*/false,
                         g_browser_process->GetApplicationLocale(),
                         prefs_.registry());
  }

  void MigrateObsoletePrefs() {
    MigrateObsoleteProfilePrefs(&prefs_, base::FilePath());
  }

  // The task environment is needed because some keyed services CHECK for
  // things like content::BrowserThread::CurrentlyOn(BrowserThread::UI).
  content::BrowserTaskEnvironment task_environment_;
  sync_preferences::TestingPrefServiceSyncable prefs_;
};

// When the deprecated `kAlwaysShowBookmarkBarOnNTP` was never set by the user,
// the migration must leave the upstream `kBookmarkBarVisibilityState` at its
// default (`kOnlyShowOnNtp`).
TEST_F(BraveBrowserPrefsTest, BookmarkBarState_Untouched_KeepsUpstreamDefault) {
  ASSERT_TRUE(
      prefs_.FindPreference(bookmarks::prefs::kAlwaysShowBookmarkBarOnNTP)
          ->IsDefaultValue());

  MigrateObsoletePrefs();

  EXPECT_EQ(
      prefs_.GetInteger(bookmarks::prefs::kBookmarkBarVisibilityState),
      static_cast<int>(bookmarks::BookmarkBarVisibilityState::kOnlyShowOnNtp));
  EXPECT_TRUE(
      prefs_.FindPreference(bookmarks::prefs::kAlwaysShowBookmarkBarOnNTP)
          ->IsDefaultValue());
}

// The deprecated "always show" state maps to `kAlwaysShow`. The upstream
// `kShowBookmarkBar` is intentionally left intact (kept in sync), while the
// deprecated `kAlwaysShowBookmarkBarOnNTP` is cleared.
TEST_F(BraveBrowserPrefsTest, BookmarkBarState_Always_Migrates) {
  brave::SetBookmarkStateForTesting(brave::BookmarkBarState::kAlways, &prefs_);

  MigrateObsoletePrefs();

  EXPECT_EQ(
      prefs_.GetInteger(bookmarks::prefs::kBookmarkBarVisibilityState),
      static_cast<int>(bookmarks::BookmarkBarVisibilityState::kAlwaysShow));
  EXPECT_TRUE(prefs_.GetBoolean(bookmarks::prefs::kShowBookmarkBar));
  EXPECT_TRUE(
      prefs_.FindPreference(bookmarks::prefs::kAlwaysShowBookmarkBarOnNTP)
          ->IsDefaultValue());
}

// The deprecated "NTP only" state maps to `kOnlyShowOnNtp`.
TEST_F(BraveBrowserPrefsTest, BookmarkBarState_Ntp_Migrates) {
  brave::SetBookmarkStateForTesting(brave::BookmarkBarState::kNtp, &prefs_);

  MigrateObsoletePrefs();

  EXPECT_EQ(
      prefs_.GetInteger(bookmarks::prefs::kBookmarkBarVisibilityState),
      static_cast<int>(bookmarks::BookmarkBarVisibilityState::kOnlyShowOnNtp));
  EXPECT_FALSE(prefs_.GetBoolean(bookmarks::prefs::kShowBookmarkBar));
  EXPECT_TRUE(
      prefs_.FindPreference(bookmarks::prefs::kAlwaysShowBookmarkBarOnNTP)
          ->IsDefaultValue());
}

// The deprecated "never show" state maps to `kAlwaysHide`.
TEST_F(BraveBrowserPrefsTest, BookmarkBarState_Never_Migrates) {
  brave::SetBookmarkStateForTesting(brave::BookmarkBarState::kNever, &prefs_);

  MigrateObsoletePrefs();

  EXPECT_EQ(
      prefs_.GetInteger(bookmarks::prefs::kBookmarkBarVisibilityState),
      static_cast<int>(bookmarks::BookmarkBarVisibilityState::kAlwaysHide));
  EXPECT_FALSE(prefs_.GetBoolean(bookmarks::prefs::kShowBookmarkBar));
  EXPECT_TRUE(
      prefs_.FindPreference(bookmarks::prefs::kAlwaysShowBookmarkBarOnNTP)
          ->IsDefaultValue());
}

// The deprecated `kMRUCyclingEnabled` was never set by the user, so the
// migration must leave the upstream `prefs::kCtrlTabMru` at its default.
TEST_F(BraveBrowserPrefsTest, MRUCycling_Untouched_KeepsUpstreamDefault) {
  ASSERT_TRUE(prefs_.FindPreference(kMRUCyclingEnabled)->IsDefaultValue());

  MigrateObsoletePrefs();

  EXPECT_TRUE(prefs_.FindPreference(prefs::kCtrlTabMru)->IsDefaultValue());
  EXPECT_FALSE(prefs_.GetBoolean(prefs::kCtrlTabMru));
  EXPECT_TRUE(prefs_.FindPreference(kMRUCyclingEnabled)->IsDefaultValue());
}

// An enabled deprecated pref carries over to the upstream pref, and the
// deprecated one is cleared.
TEST_F(BraveBrowserPrefsTest, MRUCycling_Enabled_Migrates) {
  prefs_.SetBoolean(kMRUCyclingEnabled, true);

  MigrateObsoletePrefs();

  EXPECT_TRUE(prefs_.GetBoolean(prefs::kCtrlTabMru));
  EXPECT_TRUE(prefs_.FindPreference(kMRUCyclingEnabled)->IsDefaultValue());
}

// An explicitly disabled deprecated pref carries over too, overwriting an
// already enabled upstream pref rather than leaving it on.
TEST_F(BraveBrowserPrefsTest, MRUCycling_Disabled_Migrates) {
  prefs_.SetBoolean(prefs::kCtrlTabMru, true);
  prefs_.SetBoolean(kMRUCyclingEnabled, false);

  MigrateObsoletePrefs();

  EXPECT_FALSE(prefs_.GetBoolean(prefs::kCtrlTabMru));
  EXPECT_TRUE(prefs_.FindPreference(kMRUCyclingEnabled)->IsDefaultValue());
}

// Liquid Glass prefs must be registered by the real profile-pref path and
// survive a round trip through PrefService (not just a local test registry).
TEST_F(BraveBrowserPrefsTest, LiquidGlassPrefsRegisteredAndPersisted) {
  const auto defaults = liquid_glass::LoadSettings(prefs_);
  EXPECT_FALSE(defaults.enabled);
  EXPECT_EQ(liquid_glass::kDefaultOpacity, defaults.opacity);
  EXPECT_EQ(liquid_glass::kDefaultBlur, defaults.blur);
  EXPECT_EQ(liquid_glass::Material::kSystem, defaults.material);
  EXPECT_TRUE(defaults.auto_color_scheme);
  EXPECT_TRUE(defaults.excluded_sites.empty());

  prefs_.SetBoolean(liquid_glass::prefs::kEnabled, true);
  prefs_.SetInteger(liquid_glass::prefs::kOpacity, 42);
  prefs_.SetInteger(liquid_glass::prefs::kBlur, 88);
  prefs_.SetInteger(liquid_glass::prefs::kMaterial,
                    static_cast<int>(liquid_glass::Material::kAcrylic));
  prefs_.SetBoolean(liquid_glass::prefs::kAutoColorScheme, false);
  base::ListValue sites;
  sites.Append("example.com");
  prefs_.SetUserPrefValue(liquid_glass::prefs::kExcludedSites,
                          base::Value(std::move(sites)));

  const auto updated = liquid_glass::LoadSettings(prefs_);
  EXPECT_TRUE(updated.enabled);
  EXPECT_EQ(42, updated.opacity);
  EXPECT_EQ(88, updated.blur);
  EXPECT_EQ(liquid_glass::Material::kAcrylic, updated.material);
  EXPECT_FALSE(updated.auto_color_scheme);
  ASSERT_EQ(1u, updated.excluded_sites.size());
  EXPECT_EQ("example.com", updated.excluded_sites[0]);
}

}  // namespace
