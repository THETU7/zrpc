find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(zrpc_tests test_version.cpp)
target_link_libraries(zrpc_tests PRIVATE zrpc::zrpc GTest::gtest_main)

zrpc_set_project_warnings(zrpc_tests)

gtest_discover_tests(zrpc_tests)
