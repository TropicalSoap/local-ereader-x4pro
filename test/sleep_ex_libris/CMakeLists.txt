add_executable(SleepExLibrisTest
  SleepExLibrisTest.cpp
)

target_include_directories(SleepExLibrisTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(SleepExLibrisTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SleepExLibrisTest)
