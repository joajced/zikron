include(${PROJECT_SOURCE_DIR}/cmake/Dependencies.cmake)

add_executable(zikron_tests
  cli_test.cpp
  card_test.cpp
  card_repository_test.cpp
  deck_repository_test.cpp
  scheduling_state_test.cpp
)
target_compile_features(zikron_tests PRIVATE cxx_std_23)
target_link_libraries(zikron_tests PRIVATE zikron_services SQLite3::SQLite3 GTest::gtest_main)
set_target_properties(zikron_tests PROPERTIES CXX_MODULE_STD ON)
target_compile_definitions(zikron_tests PRIVATE
  ZIKRON_EXECUTABLE="$<TARGET_FILE:zikron>"
)
add_dependencies(zikron_tests zikron)

include(GoogleTest)
gtest_discover_tests(zikron_tests
  PROPERTIES TIMEOUT 10
)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME Http.EndToEnd
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/http_test.py" $<TARGET_FILE:zikron_server>
)
set_tests_properties(Http.EndToEnd PROPERTIES TIMEOUT 30)
