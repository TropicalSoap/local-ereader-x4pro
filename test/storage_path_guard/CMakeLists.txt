add_executable(StoragePathGuardTest
  StoragePathGuardTest.cpp
  ${REPO_ROOT}/src/util/BookmarkUtil.cpp
  ${REPO_ROOT}/src/util/HighlightUtil.cpp
)

target_include_directories(StoragePathGuardTest PRIVATE
  ${REPO_ROOT}/src/util
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/OpdsParser
)

target_link_libraries(StoragePathGuardTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(StoragePathGuardTest)
