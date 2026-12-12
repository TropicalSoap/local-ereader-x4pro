#include <gtest/gtest.h>

#include "AureliusThemeMigrate.h"

TEST(AureliusThemeMigrate, SwitchesAnOldThemeOnce) {
  uint8_t theme = 4;  // Orbit
  EXPECT_TRUE(migrateToAureliusTheme(theme, false));
  EXPECT_EQ(theme, kAureliusUiTheme);
}

TEST(AureliusThemeMigrate, LeavesAManualChoiceAfterTheFlagIsSet) {
  uint8_t theme = 4;
  EXPECT_FALSE(migrateToAureliusTheme(theme, true));
  EXPECT_EQ(theme, 4);
}

TEST(AureliusThemeMigrate, RecordsTheFlagWhenAlreadyAurelius) {
  uint8_t theme = kAureliusUiTheme;
  EXPECT_TRUE(migrateToAureliusTheme(theme, false));
  EXPECT_EQ(theme, kAureliusUiTheme);
}

TEST(AureliusThemeMigrate, IgnoresASecondBoot) {
  uint8_t theme = kAureliusUiTheme;
  ASSERT_TRUE(migrateToAureliusTheme(theme, false));
  EXPECT_FALSE(migrateToAureliusTheme(theme, true));
  theme = 0;
  EXPECT_FALSE(migrateToAureliusTheme(theme, true));
  EXPECT_EQ(theme, 0);
}
