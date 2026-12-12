add_executable(EndOfBookStampTest
  EndOfBookStampTest.cpp
)

target_include_directories(EndOfBookStampTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(EndOfBookStampTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(EndOfBookStampTest)
