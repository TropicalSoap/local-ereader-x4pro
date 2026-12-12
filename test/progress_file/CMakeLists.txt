add_executable(ProgressFileTest
  ProgressFileTest.cpp
)

target_include_directories(ProgressFileTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs
  ${REPO_ROOT}/src
)

target_link_libraries(ProgressFileTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ProgressFileTest)
