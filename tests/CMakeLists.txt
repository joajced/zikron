find_package(GTest CONFIG REQUIRED)

add_executable(zikron_tests
  ${zikron_sources}
  card_test.cpp
  fsrs7_test.cpp
  review_service_test.cpp
  card_repository_test.cpp
  deck_repository_test.cpp
)

target_link_libraries(zikron_tests PRIVATE ${zikron_dependencies} GTest::gtest_main)


include(GoogleTest)
gtest_discover_tests(zikron_tests
  PROPERTIES TIMEOUT 10
)
