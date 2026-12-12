add_executable(GoalBookPickTest
  GoalBookPickTest.cpp
)

target_include_directories(GoalBookPickTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(GoalBookPickTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(GoalBookPickTest)
