find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(zrpc_tests
  test_version.cpp
  test_crs.cpp
  test_coord_transform.cpp
  test_rpc.cpp
  test_json.cpp
)
target_link_libraries(zrpc_tests PRIVATE zrpc::zrpc GTest::gtest_main)

zrpc_set_project_warnings(zrpc_tests)

gtest_discover_tests(zrpc_tests)

# The heightmap fusion test synthesizes float32 GeoTIFF rasters, so it links
# OpenCV directly (zrpc itself keeps OpenCV PRIVATE behind PIMPL).
add_executable(zrpc_heightmap_tests
  test_heightmap.cpp
)
target_link_libraries(zrpc_heightmap_tests PRIVATE zrpc::zrpc ${OpenCV_LIBS} GTest::gtest_main)

zrpc_set_project_warnings(zrpc_heightmap_tests)

gtest_discover_tests(zrpc_heightmap_tests)

# The DSM fusion test shares the heightmap synthetic-data helpers and likewise
# links OpenCV directly for raster I/O.
add_executable(zrpc_dsm_tests
  test_dsm.cpp
)
target_link_libraries(zrpc_dsm_tests PRIVATE zrpc::zrpc ${OpenCV_LIBS} GTest::gtest_main)

zrpc_set_project_warnings(zrpc_dsm_tests)

gtest_discover_tests(zrpc_dsm_tests)
