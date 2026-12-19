// Copyright 2026 The priwo Authors
//
// Registration functions, one per format group, called from module.cpp.

#ifndef BINDINGS_BINDINGS_HPP_
#define BINDINGS_BINDINGS_HPP_

#include <nanobind/nanobind.h>

namespace priwo::bindings {

void BindBits(nanobind::module_& m);
void BindPresto(nanobind::module_& m);
void BindSigproc(nanobind::module_& m);
void BindTiming(nanobind::module_& m);

}  // namespace priwo::bindings

#endif  // BINDINGS_BINDINGS_HPP_
