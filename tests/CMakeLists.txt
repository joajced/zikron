find_package(GTest CONFIG REQUIRED)

add_executable(zikron_tests
  card_test.cpp
  fsrs7_test.cpp
  review_service_test.cpp
  card_repository_test.cpp
  deck_repository_test.cpp
)
target_compile_features(zikron_tests PRIVATE cxx_std_23)
target_link_libraries(zikron_tests PRIVATE zikron_services unofficial::sqlite3::sqlite3 GTest::gtest_main)
set_target_properties(zikron_tests PROPERTIES CXX_MODULE_STD ON)

include(GoogleTest)
gtest_discover_tests(zikron_tests
  PROPERTIES TIMEOUT 10
)
