add_executable(RecentProgressPolicyTest
  RecentProgressPolicyTest.cpp
)

target_include_directories(RecentProgressPolicyTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(RecentProgressPolicyTest PRIVATE
  GTest::gtest_main
)

gtest_discover_tests(RecentProgressPolicyTest)
