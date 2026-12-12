add_executable(HudRowsTest
  HudRowsTest.cpp
)

target_include_directories(HudRowsTest PRIVATE
  ${REPO_ROOT}/src/components
)

target_link_libraries(HudRowsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(HudRowsTest)
