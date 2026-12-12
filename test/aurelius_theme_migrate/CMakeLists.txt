add_executable(AureliusThemeMigrateTest
  AureliusThemeMigrateTest.cpp
)

target_include_directories(AureliusThemeMigrateTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(AureliusThemeMigrateTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(AureliusThemeMigrateTest)
