// Copyright 2026 The priwo Authors
//
// The priwo._core extension module.

#include <nanobind/nanobind.h>

#include "bindings/bindings.hpp"

// The macro expands to code that bugprone-signed-bitwise flags.
NB_MODULE(_core, m) {  // NOLINT(bugprone-signed-bitwise)
  m.doc() = "C++ backend of priwo. Use the functions in priwo instead.";
  priwo::bindings::BindBits(m);
  priwo::bindings::BindPresto(m);
  priwo::bindings::BindSigproc(m);
  priwo::bindings::BindTiming(m);
}
