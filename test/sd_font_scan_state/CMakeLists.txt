add_executable(SdFontScanStateTest
  SdFontScanStateTest.cpp
)

target_include_directories(SdFontScanStateTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(SdFontScanStateTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SdFontScanStateTest)
