add_executable(ReadingCalendarTest
  ReadingCalendarTest.cpp
)

target_include_directories(ReadingCalendarTest PRIVATE
  ${REPO_ROOT}/lib/hal
)

target_link_libraries(ReadingCalendarTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReadingCalendarTest)
