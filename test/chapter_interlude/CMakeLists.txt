add_executable(ChapterInterludeTest
  ChapterInterludeTest.cpp
)

target_include_directories(ChapterInterludeTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(ChapterInterludeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ChapterInterludeTest)
