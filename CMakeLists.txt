cmake_minimum_required(VERSION 3.18...3.31)
project(priwo LANGUAGES CXX)

if(NOT SKBUILD)
  message(
    WARNING
      "This CMake file is meant to be run by scikit-build-core.\n"
      "Developers: pip install nanobind scikit-build-core[pyproject], then\n"
      "  pip install -e . --no-build-isolation -Ceditable.rebuild=true\n"
      "To build and run the C++ unit tests on their own:\n"
      "  cmake -S . -B build/cpp -DPRIWO_BUILD_TESTS=ON && "
      "cmake --build build/cpp && ctest --test-dir build/cpp")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# No C++20 modules; scanning only adds GCC-specific flags that clang-tidy
# rejects.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(PRIWO_BUILD_TESTS "Build the C++ unit tests (GoogleTest)." OFF)
option(PRIWO_USE_OPENMP "Use OpenMP in the bit-packing kernels." ON)

# ---------------------------------------------------------------------------
# Core library: pure C++20, no Python, no exceptions.
# ---------------------------------------------------------------------------
add_library(
  priwo_core STATIC
  cpp/priwo/base/array.cpp
  cpp/priwo/base/file.cpp
  cpp/priwo/base/status.cpp
  cpp/priwo/base/text.cpp
  cpp/priwo/bits/bits.cpp
  cpp/priwo/presto/bestprof.cpp
  cpp/priwo/presto/inf.cpp
  cpp/priwo/presto/pfd.cpp
  cpp/priwo/presto/series.cpp
  cpp/priwo/sigproc/data.cpp
  cpp/priwo/sigproc/header.cpp
  cpp/priwo/timing/polycos.cpp
  cpp/priwo/timing/residuals.cpp
  cpp/priwo/timing/toas.cpp)
target_include_directories(priwo_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/cpp)
set_target_properties(priwo_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_options(priwo_core PRIVATE /W4 /EHs-c-)
  target_compile_definitions(priwo_core PRIVATE _HAS_EXCEPTIONS=0)
else()
  target_compile_options(priwo_core PRIVATE -Wall -Wextra -Wpedantic
                                            -fno-exceptions)
endif()

if(PRIWO_USE_OPENMP)
  find_package(OpenMP COMPONENTS CXX)
  if(OpenMP_CXX_FOUND)
    target_link_libraries(priwo_core PUBLIC OpenMP::OpenMP_CXX)
    target_compile_definitions(priwo_core PRIVATE PRIWO_USE_OPENMP)
  else()
    message(STATUS "OpenMP not found: parallel=True will run serially.")
  endif()
endif()

# ---------------------------------------------------------------------------
# Python extension: the only place where exceptions are allowed.
# ---------------------------------------------------------------------------
if(SKBUILD OR PRIWO_BUILD_PYTHON)
  find_package(
    Python 3.10 REQUIRED
    COMPONENTS Interpreter Development.Module
    OPTIONAL_COMPONENTS Development.SABIModule)
  find_package(nanobind CONFIG REQUIRED)
  nanobind_add_module(
    _core
    STABLE_ABI
    NB_STATIC
    LTO
    cpp/bindings/bits.cpp
    cpp/bindings/convert.cpp
    cpp/bindings/module.cpp
    cpp/bindings/presto.cpp
    cpp/bindings/sigproc.cpp
    cpp/bindings/timing.cpp)
  target_link_libraries(_core PRIVATE priwo_core)
  install(TARGETS _core LIBRARY DESTINATION priwo)

  nanobind_add_stub(
    _core_stub
    MODULE _core
    OUTPUT _core.pyi
    PYTHON_PATH $<TARGET_FILE_DIR:_core>
    DEPENDS _core)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/_core.pyi DESTINATION priwo)
endif()

# ---------------------------------------------------------------------------
# C++ unit tests.
# ---------------------------------------------------------------------------
if(PRIWO_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
  enable_testing()
  include(GoogleTest)
  add_executable(
    priwo_tests
    cpp/priwo/base/status_test.cpp
    cpp/priwo/base/text_test.cpp
    cpp/priwo/bits/bits_test.cpp
    cpp/priwo/presto/presto_test.cpp
    cpp/priwo/timing/timing_test.cpp
    cpp/priwo/sigproc/header_test.cpp)
  target_link_libraries(priwo_tests PRIVATE priwo_core GTest::gtest_main)
  target_compile_definitions(
    priwo_tests PRIVATE PRIWO_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
  gtest_discover_tests(priwo_tests)
endif()
