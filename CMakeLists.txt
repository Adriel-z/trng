# ============================================================================
# trng - True Random Number Generator library
# SPDX-License-Identifier: MIT
#
# Build options:
#   TRNG_BUILD_SHARED   build the shared library        (default ON)
#   TRNG_BUILD_STATIC   build the static library        (default ON)
#   TRNG_BUILD_TOOLS    build CLI tools (demo/bench/stats/gen) (default ON)
#   TRNG_BUILD_TESTS    build unit tests                (default ON)
#   TRNG_ENABLE_RDRAND  compile RDRAND entropy support  (default ON, auto-detected)
#   TRNG_ENABLE_SANITIZERS  ASan/UBSan in Debug builds  (default OFF)
#   TRNG_INSTALL        install targets                 (default ON)
#
# Examples:
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build -j
#   ctest --test-dir build --output-on-failure
# ============================================================================

cmake_minimum_required(VERSION 3.20)
project(trng VERSION 1.0.0 LANGUAGES C CXX
        DESCRIPTION "Industry-grade true random number generator library")

include(GNUInstallDirs)
include(CTest)

option(TRNG_BUILD_SHARED "Build shared library" ON)
option(TRNG_BUILD_STATIC "Build static library" ON)
option(TRNG_BUILD_TOOLS "Build command-line tools" ON)
option(TRNG_BUILD_TESTS "Build unit tests" ON)
option(TRNG_ENABLE_RDRAND "Enable RDRAND entropy support" ON)
option(TRNG_ENABLE_SANITIZERS "Enable Address/UB sanitizers in Debug" OFF)
option(TRNG_INSTALL "Generate install targets" ON)

if(NOT TRNG_BUILD_SHARED AND NOT TRNG_BUILD_STATIC)
  message(FATAL_ERROR "At least one of TRNG_BUILD_SHARED/TRNG_BUILD_STATIC must be ON")
endif()

if(NOT TRNG_ENABLE_RDRAND)
  add_compile_definitions(TRNG_DISABLE_RDRAND)
endif()

set(TRNG_PUBLIC_HEADERS
    include/trng/trng.h
    include/trng/error.h
    include/trng/version.h)
set(TRNG_CPP_HEADERS
    include/trng/chacha20.hpp
    include/trng/engine.hpp
    include/trng/entropy.hpp
    include/trng/generator.hpp
    include/trng/random.hpp
    include/trng/uniform.hpp
    include/trng/wipe.hpp)
set(TRNG_SOURCES
    src/chacha20.cpp
    src/engine.cpp
    src/entropy.cpp
    src/error.cpp
    src/generator.cpp
    src/random.cpp
    src/trng.cpp
    src/wipe.cpp)

# ---------------------------------------------------------------------------
# Static library (default target: trng::trng)
# ---------------------------------------------------------------------------
if(TRNG_BUILD_STATIC)
  add_library(trng_static STATIC ${TRNG_SOURCES} ${TRNG_PUBLIC_HEADERS} ${TRNG_CPP_HEADERS})
  add_library(trng::trng ALIAS trng_static)
  target_include_directories(trng_static PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
  target_compile_features(trng_static PUBLIC cxx_std_17)
  set_target_properties(trng_static PROPERTIES
      OUTPUT_NAME trng
      POSITION_INDEPENDENT_CODE ON)
  target_compile_options(trng_static PRIVATE
      $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion>)
endif()

# ---------------------------------------------------------------------------
# Shared library (target: trng::trng_shared)
# ---------------------------------------------------------------------------
if(TRNG_BUILD_SHARED)
  add_library(trng_shared SHARED ${TRNG_SOURCES} ${TRNG_PUBLIC_HEADERS} ${TRNG_CPP_HEADERS})
  add_library(trng::trng_shared ALIAS trng_shared)
  target_include_directories(trng_shared PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
  target_compile_features(trng_shared PUBLIC cxx_std_17)
  target_compile_definitions(trng_shared PRIVATE TRNG_BUILDING_SHARED)
  set_target_properties(trng_shared PROPERTIES
      OUTPUT_NAME trng
      VERSION ${PROJECT_VERSION}
      SOVERSION ${PROJECT_VERSION_MAJOR})
  target_compile_options(trng_shared PRIVATE
      $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wshadow -Wconversion>)
endif()

# ---------------------------------------------------------------------------
# Tools
# ---------------------------------------------------------------------------
if(TRNG_BUILD_TOOLS)
  set(TRNG_TOOLS trng-demo trng-bench trng-stats trng-gen)
  foreach(tool ${TRNG_TOOLS})
    add_executable(${tool} tools/${tool}.cpp)
    target_link_libraries(${tool} PRIVATE trng::trng)
    target_compile_options(${tool} PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>)
  endforeach()
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(TRNG_BUILD_TESTS)
  enable_testing()
  set(TRNG_TESTS test_chacha20 test_uniform test_api test_concurrency)
  foreach(t ${TRNG_TESTS})
    add_executable(${t} tests/${t}.cpp)
    target_link_libraries(${t} PRIVATE trng::trng)
    target_compile_options(${t} PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>)
    add_test(NAME ${t} COMMAND ${t})
  endforeach()

  # Pure C99 test: proves trng.h is C-compatible.
  add_executable(test_c_api tests/test_c_api.c)
  target_link_libraries(test_c_api PRIVATE trng::trng)
  target_compile_options(test_c_api PRIVATE -std=c99 -Wall -Wextra -Wpedantic)
  add_test(NAME test_c_api COMMAND test_c_api)

  set_tests_properties(test_chacha20 test_uniform test_api test_concurrency test_c_api
      PROPERTIES TIMEOUT 120)
endif()

# ---------------------------------------------------------------------------
# Sanitizers (Debug only) - applied to every target so the ASan/UBSan
# runtime is linked into each final executable. Must run after the
# tool/test targets are defined.
# ---------------------------------------------------------------------------
if(TRNG_ENABLE_SANITIZERS)
  set(_san_flags -fsanitize=address,undefined -fno-omit-frame-pointer)
  foreach(tgt trng_static trng_shared)
    if(TARGET ${tgt})
      target_compile_options(${tgt} PRIVATE ${_san_flags})
      target_link_options(${tgt} PRIVATE ${_san_flags})
    endif()
  endforeach()
  if(TRNG_BUILD_TOOLS)
    foreach(tool ${TRNG_TOOLS})
      target_compile_options(${tool} PRIVATE ${_san_flags})
      target_link_options(${tool} PRIVATE ${_san_flags})
    endforeach()
  endif()
  if(TRNG_BUILD_TESTS)
    foreach(t ${TRNG_TESTS} test_c_api)
      target_compile_options(${t} PRIVATE ${_san_flags})
      target_link_options(${t} PRIVATE ${_san_flags})
    endforeach()
  endif()
endif()

# ---------------------------------------------------------------------------
# Install & export
# ---------------------------------------------------------------------------
if(TRNG_INSTALL)
  install(FILES ${TRNG_PUBLIC_HEADERS} ${TRNG_CPP_HEADERS}
      DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/trng)

  set(TRNG_INSTALL_TARGETS "")
  if(TRNG_BUILD_STATIC)
    list(APPEND TRNG_INSTALL_TARGETS trng_static)
  endif()
  if(TRNG_BUILD_SHARED)
    list(APPEND TRNG_INSTALL_TARGETS trng_shared)
  endif()

  install(TARGETS ${TRNG_INSTALL_TARGETS}
      EXPORT trngTargets
      ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
      LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

  install(EXPORT trngTargets
      FILE trngTargets.cmake
      NAMESPACE trng::
      DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/trng)

  # CMake package config + version file.
  include(CMakePackageConfigHelpers)
  configure_package_config_file(
      cmake/trngConfig.cmake.in
      ${CMAKE_CURRENT_BINARY_DIR}/trngConfig.cmake
      INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/trng)
  write_basic_package_version_file(
      ${CMAKE_CURRENT_BINARY_DIR}/trngConfigVersion.cmake
      VERSION ${PROJECT_VERSION}
      COMPATIBILITY SameMajorVersion)
  install(FILES
      ${CMAKE_CURRENT_BINARY_DIR}/trngConfig.cmake
      ${CMAKE_CURRENT_BINARY_DIR}/trngConfigVersion.cmake
      DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/trng)

  # pkg-config file.
  configure_file(cmake/trng.pc.in ${CMAKE_CURRENT_BINARY_DIR}/trng.pc @ONLY)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/trng.pc
      DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

  # Docs & license.
  install(FILES LICENSE README.md README.zh-CN.md CHANGELOG.md SECURITY.md
      DESTINATION ${CMAKE_INSTALL_DOCDIR})
  install(FILES docs/DEVELOPMENT_GUIDE.md
      DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()
