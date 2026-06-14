cmake_minimum_required(VERSION 3.20)

project(zrpc
  VERSION 0.1.0
  DESCRIPTION "Rational Polynomial Coefficient (RPC) tools for satellite imagery"
  LANGUAGES CXX
)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json so clangd and clang-tidy can find build flags.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to a release build for single-config generators.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
    Debug Release RelWithDebInfo MinSizeRel)
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(ZRPC_BUILD_TESTS        "Build the zrpc unit tests"                        ON)
option(ZRPC_BUILD_TOOLS        "Build the zrpc command line tools"                ON)
option(ZRPC_WARNINGS_AS_ERRORS "Treat compiler warnings as errors"                OFF)
option(ZRPC_ENABLE_CLANG_TIDY  "Run clang-tidy on every compiled source"          OFF)
option(ZRPC_ENABLE_SANITIZERS  "Enable address & undefined-behavior sanitizers"   OFF)

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(StaticAnalyzers)
include(Sanitizers)

# ---------------------------------------------------------------------------
# Third-party dependencies
# ---------------------------------------------------------------------------
find_package(GDAL REQUIRED)
find_package(OpenCV REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Eigen3 CONFIG REQUIRED)

message(STATUS "zrpc: GDAL ${GDAL_VERSION}, OpenCV ${OpenCV_VERSION}, nlohmann_json ${nlohmann_json_VERSION}, Eigen3 ${Eigen3_VERSION}")

# Wire clang-tidy into the compile step (opt-in via ZRPC_ENABLE_CLANG_TIDY or the
# `tidy` preset). Must be called before targets are defined.
zrpc_setup_clang_tidy()

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
add_library(zrpc
  src/version.cpp
  src/crs.cpp
  src/coord_transform.cpp
  src/rpc.cpp
  src/heightmap.cpp
  src/dsm.cpp
)
add_library(zrpc::zrpc ALIAS zrpc)

target_include_directories(zrpc
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# GDAL and OpenCV are implementation-only dependencies: the public zrpc headers
# expose none of their types (PIMPL), so they link PRIVATE. GDAL's include dir
# is added SYSTEM/PRIVATE so consumers of zrpc never see GDAL headers.
# nlohmann_json and Eigen3 are PUBLIC: include/zrpc/json.h and include/zrpc/rpc.h
# are public headers that expose nlohmann::json and Eigen::Vector{2,3}d, so
# consumers must see those include paths. GDAL/OpenCV stay PRIVATE (PIMPL).
target_link_libraries(zrpc
  PUBLIC nlohmann_json::nlohmann_json Eigen3::Eigen
  PRIVATE GDAL::GDAL ${OpenCV_LIBS})

get_target_property(_gdal_iface_inc GDAL::GDAL INTERFACE_INCLUDE_DIRECTORIES)
if(_gdal_iface_inc)
  target_include_directories(zrpc SYSTEM PRIVATE ${_gdal_iface_inc})
endif()

# Expose the project version (from project() VERSION) to sources and consumers.
target_compile_definitions(zrpc PUBLIC ZRPC_VERSION="${PROJECT_VERSION}")

zrpc_set_project_warnings(zrpc)
zrpc_enable_sanitizers(zrpc)

# ---------------------------------------------------------------------------
# Subdirectories
# ---------------------------------------------------------------------------
if(ZRPC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(ZRPC_BUILD_TOOLS)
  add_subdirectory(tools)
endif()

# A standalone `tidy` target that runs clang-tidy over the library sources
# using the generated compile_commands.json (works from any preset).
zrpc_add_tidy_target(zrpc)
