add_executable(TabHitTest
  TabHitTest.cpp
)

target_include_directories(TabHitTest PRIVATE
  ${REPO_ROOT}/src/components
)

target_link_libraries(TabHitTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TabHitTest)
