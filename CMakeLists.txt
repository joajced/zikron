cmake_minimum_required(VERSION 4.3)

# Match sentinet's CMake 4.3 import-std gate; recheck it before upgrading CMake.
if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.4")
  message(FATAL_ERROR "Use CMake 4.3.x: the experimental import std gate is version-specific.")
endif()
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")

option(BUILD_TESTING "Build Zikron tests" ON)
if(BUILD_TESTING)
  list(APPEND VCPKG_MANIFEST_FEATURES tests)
endif()

project(zikron LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT "23" IN_LIST CMAKE_CXX_COMPILER_IMPORT_STD)
  message(FATAL_ERROR "C++23 import std is unavailable. Use the WSL Clang 19/libc++ presets.")
endif()

add_library(zikron_core STATIC
  src/Uuid.cpp
  src/cards/Card.cpp
  src/cards/CardType.cpp
  src/decks/Deck.cpp
  src/review/Fsrs7.cpp
  src/review/ReviewHistoryEntry.cpp
  include/zikron/Uuid.hpp
  include/zikron/cards/Card.hpp
  include/zikron/cards/CardType.hpp
  include/zikron/decks/Deck.hpp
  include/zikron/review/Fsrs7.hpp
  include/zikron/review/ReviewHistoryEntry.hpp
)

target_include_directories(zikron_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_compile_features(zikron_core PUBLIC cxx_std_23)
set_target_properties(zikron_core PROPERTIES CXX_MODULE_STD ON)

# SQLite integration
find_package(unofficial-sqlite3 CONFIG REQUIRED)
find_package(jsoncpp CONFIG REQUIRED)
find_package(LibXml2 REQUIRED)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/persistence/schema.sql)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/persistence/schema.sql" ZIKRON_SCHEMA_SQL)
configure_file(src/persistence/Schema.hpp.in generated/Schema.hpp @ONLY)

add_library(zikron_persistence STATIC
  src/persistence/CardRepository.cpp
  src/persistence/CardTypeRepository.cpp
  src/persistence/DeckRepository.cpp
  src/persistence/SqliteDatabase.cpp
  src/persistence/CardSerialization.cpp
  src/persistence/schema.sql
  include/zikron/persistence/DeckRepository.hpp
  include/zikron/persistence/CardRepository.hpp
  include/zikron/persistence/CardTypeRepository.hpp
  include/zikron/persistence/SqliteDatabase.hpp
)

target_link_libraries(zikron_persistence
  PUBLIC zikron_core
  PRIVATE unofficial::sqlite3::sqlite3 JsonCpp::JsonCpp LibXml2::LibXml2
)

target_include_directories(zikron_persistence PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_target_properties(zikron_persistence PROPERTIES CXX_MODULE_STD ON)

add_library(zikron_services STATIC
  src/cards/CardService.cpp
  src/cards/CardTypeService.cpp
  src/decks/DeckService.cpp
  src/review/ReviewService.cpp
  include/zikron/cards/CardService.hpp
  include/zikron/cards/CardTypeService.hpp
  include/zikron/decks/DeckService.hpp
  include/zikron/review/ReviewService.hpp
)
target_link_libraries(zikron_services PUBLIC zikron_core zikron_persistence)
set_target_properties(zikron_services PROPERTIES CXX_MODULE_STD ON)

find_package(Drogon CONFIG REQUIRED)
find_package(Trantor CONFIG REQUIRED)
find_package(jsoncpp CONFIG REQUIRED)

add_executable(zikron_server
  src/server/main.cpp
  src/server/ApiController.cpp
  include/zikron/server/ApiController.hpp
  include/zikron/server/ServerConfig.hpp
)
target_link_libraries(zikron_server PRIVATE
  zikron_services
  Drogon::Drogon
  Trantor::Trantor
  JsonCpp::JsonCpp
)
set_target_properties(zikron_server PROPERTIES CXX_MODULE_STD ON)

add_subdirectory(web)
add_dependencies(zikron_server zikron_web)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

install(TARGETS zikron_server RUNTIME DESTINATION .)
install(DIRECTORY "${PROJECT_BINARY_DIR}/web-dist/" DESTINATION web-dist)
