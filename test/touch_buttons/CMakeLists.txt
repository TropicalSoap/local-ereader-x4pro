add_executable(TouchButtonsTest
  TouchButtonsTest.cpp
)

target_include_directories(TouchButtonsTest PRIVATE
  ${REPO_ROOT}/src/components
)

target_link_libraries(TouchButtonsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TouchButtonsTest)
