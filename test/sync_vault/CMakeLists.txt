# ArduinoJson: the copy PlatformIO already fetched when there is one, else the same tag.
set(SYNC_VAULT_AJSON "")
foreach(env x4pro default x4c)
  if(NOT SYNC_VAULT_AJSON AND EXISTS ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src/ArduinoJson.h)
    set(SYNC_VAULT_AJSON ${REPO_ROOT}/.pio/libdeps/${env}/ArduinoJson/src)
  endif()
endforeach()
if(NOT SYNC_VAULT_AJSON)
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
  set(SYNC_VAULT_AJSON ${arduinojson_SOURCE_DIR}/src)
endif()

add_executable(SyncVaultTest
  SyncVaultTest.cpp
  ${REPO_ROOT}/lib/SyncVault/SyncVault.cpp
  ${REPO_ROOT}/lib/SyncVault/BleSyncProtocol.cpp
  ${REPO_ROOT}/lib/GoalVault/GoalVault.cpp
)

target_include_directories(SyncVaultTest PRIVATE
  ${REPO_ROOT}/lib/GoalVault
  ${REPO_ROOT}/lib/SyncVault
  ${SYNC_VAULT_AJSON}
)

target_link_libraries(SyncVaultTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SyncVaultTest)

# Synced EPUB spot -> paragraph -> page, against the real XHTML resolver.
add_executable(SyncLandingTest
  SyncLandingTest.cpp
  ${REPO_ROOT}/lib/SyncVault/SyncVault.cpp
  ${REPO_ROOT}/lib/GoalVault/GoalVault.cpp
  ${REPO_ROOT}/lib/KOReaderSync/ChapterXPathResolver.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
  ${REPO_ROOT}/lib/expat/xmlparse.c
  ${REPO_ROOT}/lib/expat/xmlrole.c
  ${REPO_ROOT}/lib/expat/xmltok.c
)

target_include_directories(SyncLandingTest PRIVATE
  ${REPO_ROOT}/test/koreader_xpath_resolver/stubs
  ${REPO_ROOT}/lib/SyncVault
  ${REPO_ROOT}/lib/GoalVault
  ${REPO_ROOT}/lib/KOReaderSync
  ${REPO_ROOT}/lib/Epub
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/lib/XmlParserUtils
  ${REPO_ROOT}/lib/expat
  ${SYNC_VAULT_AJSON}
)

target_compile_definitions(SyncLandingTest PRIVATE
  XML_CONTEXT_BYTES=1024
  XML_GE=0
)

target_link_libraries(SyncLandingTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SyncLandingTest)
