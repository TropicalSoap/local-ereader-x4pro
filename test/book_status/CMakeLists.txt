# ArduinoJson: the copy PlatformIO already fetched when there is one, else the same tag.
set(BOOK_STATUS_AJSON "")
foreach(env x4pro default x4c)
  if(NOT BOOK_STATUS_AJSON AND EXISTS ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src/ArduinoJson.h)
    set(BOOK_STATUS_AJSON ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src)
  endif()
endforeach()
if(NOT BOOK_STATUS_AJSON)
  include(FetchContent)
  FetchContent_Declare(
    ArduinoJson
    GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
    GIT_TAG v7.4.2
  )
  FetchContent_GetProperties(ArduinoJson)
  if(NOT arduinojson_POPULATED)
    FetchContent_Populate(ArduinoJson)
  endif()
  set(BOOK_STATUS_AJSON ${arduinojson_SOURCE_DIR}/src)
endif()

add_executable(BookStatusTest
  BookStatusTest.cpp
  ${REPO_ROOT}/lib/BookStatus/BookStatus.cpp
  ${REPO_ROOT}/lib/GoalVault/GoalVault.cpp
)

target_include_directories(BookStatusTest PRIVATE
  ${REPO_ROOT}/lib/GoalVault
  ${REPO_ROOT}/lib/BookStatus
  ${BOOK_STATUS_AJSON}
)

target_link_libraries(BookStatusTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BookStatusTest)
