add_executable(ChapterKickerTest
  ChapterKickerTest.cpp
)

target_include_directories(ChapterKickerTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(ChapterKickerTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ChapterKickerTest)
