// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/renderer/liquid_glass_renderer_config.h"

#include <string>
#include <vector>

#include "base/functional/bind.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace liquid_glass {

TEST(LiquidGlassRendererConfigTest, NotifiesOnlyOnChange) {
  auto& config = LiquidGlassRendererConfig::Get();
  int notifications = 0;
  auto subscription = config.Subscribe(
      base::BindRepeating([](int* count) { ++*count; },
                          base::Unretained(&notifications)));

  config.Set(false, "", {});
  EXPECT_EQ(0, notifications);

  config.Set(true, "html { background: transparent; }", {"example.com"});
  EXPECT_EQ(1, notifications);
  EXPECT_TRUE(config.enabled());
  EXPECT_EQ("html { background: transparent; }", config.style_sheet());
  ASSERT_EQ(1u, config.excluded_sites().size());
  EXPECT_EQ("example.com", config.excluded_sites()[0]);

  config.Set(true, "html { background: transparent; }", {"example.com"});
  EXPECT_EQ(1, notifications);

  config.Set(false, "", {});
  EXPECT_EQ(2, notifications);
  EXPECT_FALSE(config.enabled());
  EXPECT_TRUE(config.style_sheet().empty());
  EXPECT_TRUE(config.excluded_sites().empty());
}

}  // namespace liquid_glass
