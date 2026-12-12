# ArduinoJson: the copy PlatformIO already fetched when there is one, else the same tag.
set(MARK_VAULT_AJSON "")
foreach(env x4pro default x4c)
  if(NOT MARK_VAULT_AJSON AND EXISTS ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src/ArduinoJson.h)
    set(MARK_VAULT_AJSON ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src)
  endif()
endforeach()
if(NOT MARK_VAULT_AJSON)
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
  set(MARK_VAULT_AJSON ${arduinojson_SOURCE_DIR}/src)
endif()

add_executable(MarkVaultTest
  MarkVaultTest.cpp
  ${REPO_ROOT}/lib/MarkVault/MarkVault.cpp
  ${REPO_ROOT}/lib/GoalVault/GoalVault.cpp
)

target_include_directories(MarkVaultTest PRIVATE
  ${REPO_ROOT}/lib/GoalVault
  ${REPO_ROOT}/lib/MarkVault
  ${MARK_VAULT_AJSON}
)

target_link_libraries(MarkVaultTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(MarkVaultTest)
