cmake_minimum_required(VERSION 3.18...3.31)
project(priwo LANGUAGES CXX)

if(NOT SKBUILD)
  message(
    WARNING
      "This CMake file is meant to be run by scikit-build-core.\n"
      "Developers: pip install nanobind scikit-build-core[pyproject], then\n"
      "  pip install -e . --no-build-isolation -Ceditable.rebuild=true")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# No C++20 modules; scanning only adds GCC-specific flags that clang-tidy
# rejects.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(PRIWO_USE_OPENMP "Use OpenMP in the bit-packing kernels." ON)

set(PRIWO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/priwo)

# ---------------------------------------------------------------------------
# Core library: pure C++20, no Python, no exceptions.
# ---------------------------------------------------------------------------
add_library(
  priwo_core STATIC
  ${PRIWO_DIR}/base/array.cpp
  ${PRIWO_DIR}/base/file.cpp
  ${PRIWO_DIR}/base/status.cpp
  ${PRIWO_DIR}/base/text.cpp
  ${PRIWO_DIR}/bits/bits.cpp
  ${PRIWO_DIR}/gmrt/fields.cpp
  ${PRIWO_DIR}/gmrt/header.cpp
  ${PRIWO_DIR}/gmrt/raw.cpp
  ${PRIWO_DIR}/presto/bestprof.cpp
  ${PRIWO_DIR}/presto/inf.cpp
  ${PRIWO_DIR}/presto/pfd.cpp
  ${PRIWO_DIR}/presto/series.cpp
  ${PRIWO_DIR}/sigproc/data.cpp
  ${PRIWO_DIR}/sigproc/header.cpp
  ${PRIWO_DIR}/spotlight/header.cpp
  ${PRIWO_DIR}/timing/parfile.cpp
  ${PRIWO_DIR}/timing/polycos.cpp
  ${PRIWO_DIR}/timing/residuals.cpp
  ${PRIWO_DIR}/timing/toas.cpp)
target_include_directories(priwo_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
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
# Python extension priwo._priwo: the only place where exceptions are allowed.
# ---------------------------------------------------------------------------
find_package(
  Python 3.10 REQUIRED
  COMPONENTS Interpreter Development.Module
  OPTIONAL_COMPONENTS Development.SABIModule)
find_package(nanobind CONFIG REQUIRED)
nanobind_add_module(
  _priwo
  STABLE_ABI
  NB_STATIC
  LTO
  ${PRIWO_DIR}/bindings/bits.cpp
  ${PRIWO_DIR}/bindings/convert.cpp
  ${PRIWO_DIR}/bindings/module.cpp
  ${PRIWO_DIR}/bindings/presto.cpp
  ${PRIWO_DIR}/bindings/sigproc.cpp
  ${PRIWO_DIR}/bindings/telescopes.cpp
  ${PRIWO_DIR}/bindings/timing.cpp)
target_link_libraries(_priwo PRIVATE priwo_core)
install(TARGETS _priwo LIBRARY DESTINATION priwo)
