add_executable(HomeTelemetryTest
  HomeTelemetryTest.cpp
)

target_include_directories(HomeTelemetryTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(HomeTelemetryTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(HomeTelemetryTest)
