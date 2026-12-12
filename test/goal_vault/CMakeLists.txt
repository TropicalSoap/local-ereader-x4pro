# ArduinoJson: the copy PlatformIO already fetched when there is one, else the same tag.
set(GOAL_VAULT_AJSON "")
foreach(env x4pro default x4c)
  if(NOT GOAL_VAULT_AJSON AND EXISTS ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src/ArduinoJson.h)
    set(GOAL_VAULT_AJSON ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src)
  endif()
endforeach()
if(NOT GOAL_VAULT_AJSON)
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
  set(GOAL_VAULT_AJSON ${arduinojson_SOURCE_DIR}/src)
endif()

add_executable(GoalVaultTest
  GoalVaultTest.cpp
  ${REPO_ROOT}/lib/GoalVault/GoalVault.cpp
)

target_include_directories(GoalVaultTest PRIVATE
  ${REPO_ROOT}/lib/GoalVault
  ${GOAL_VAULT_AJSON}
)

target_link_libraries(GoalVaultTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(GoalVaultTest)
