cmake_minimum_required(VERSION 4.3)

if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.4")
  message(FATAL_ERROR "Use CMake 4.3.x: the experimental import std gate is version-specific.")
endif()
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")

option(BUILD_TESTING "Build Zikron tests" ON)
if(BUILD_TESTING)
  list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(zikron VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)

if(NOT "23" IN_LIST CMAKE_CXX_COMPILER_IMPORT_STD)
  message(FATAL_ERROR "C++23 import std is unavailable. Use a matching Clang and libc++ toolchain with the standard library module sources installed.")
endif()

find_package(unofficial-sqlite3 CONFIG REQUIRED)
find_package(jsoncpp CONFIG REQUIRED)
find_package(LibXml2 REQUIRED)
find_package(utf8proc CONFIG REQUIRED)
find_package(Drogon CONFIG REQUIRED)
find_package(Trantor CONFIG REQUIRED)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/persistence/schema.sql)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/persistence/schema.sql" ZIKRON_SCHEMA_SQL)
configure_file(src/persistence/Schema.hpp.in generated/Schema.hpp @ONLY)

set(emoji_manifest "${CMAKE_CURRENT_SOURCE_DIR}/frontend/src/assets/noto-emoji/manifest.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${emoji_manifest}")
file(READ "${emoji_manifest}" ZIKRON_EMOJI_MANIFEST)
configure_file(src/decks/EmojiManifest.hpp.in generated/EmojiManifest.hpp @ONLY)

include_directories("${PROJECT_SOURCE_DIR}/include" "${PROJECT_BINARY_DIR}/generated")
set(zikron_sources
  src/Uuid.cpp
  src/cards/Card.cpp
  src/cards/Template.cpp
  src/cards/CardService.cpp
  src/cards/TemplateService.cpp
  src/decks/Deck.cpp
  src/decks/DeckService.cpp
  src/review/Fsrs7.cpp
  src/review/ReviewHistoryEntry.cpp
  src/review/ReviewService.cpp
  src/persistence/CardRepository.cpp
  src/persistence/TemplateRepository.cpp
  src/persistence/DeckRepository.cpp
  src/persistence/ReviewHistoryRepository.cpp
  src/persistence/SqliteDatabase.cpp
  src/persistence/CardSerialization.cpp
  src/persistence/BrowseSearch.cpp
)

add_library(zikron_objects OBJECT ${zikron_sources})
target_link_libraries(zikron_objects PUBLIC unofficial::sqlite3::sqlite3 JsonCpp::JsonCpp LibXml2::LibXml2 utf8proc::utf8proc)
add_executable(zikron src/main.cpp src/ApiController.cpp)
target_compile_definitions(zikron PRIVATE ZIKRON_VERSION="${PROJECT_VERSION}")
target_link_libraries(zikron PRIVATE zikron_objects Drogon::Drogon Trantor::Trantor)

include(frontend/CMakeLists.txt)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

install(TARGETS zikron RUNTIME DESTINATION .)
install(DIRECTORY "${PROJECT_BINARY_DIR}/frontend-dist/" DESTINATION frontend-dist)
