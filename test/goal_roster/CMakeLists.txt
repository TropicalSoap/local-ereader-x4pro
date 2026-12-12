add_executable(GoalRosterMeasureTest
  GoalRosterMeasureTest.cpp
)

target_include_directories(GoalRosterMeasureTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(GoalRosterMeasureTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(GoalRosterMeasureTest)
