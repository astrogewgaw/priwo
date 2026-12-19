// Copyright 2026 The priwo Authors
//
// Registration functions, one per submodule of priwo._priwo, called from
// module.cpp.

#ifndef PRIWO_BINDINGS_BINDINGS_HPP_
#define PRIWO_BINDINGS_BINDINGS_HPP_

#include <nanobind/nanobind.h>

namespace priwo::bindings {

void BindBits(nanobind::module_& m);
void BindGmrt(nanobind::module_& m);
void BindGuppi(nanobind::module_& m);
void BindPresto(nanobind::module_& m);
void BindSigproc(nanobind::module_& m);
void BindSpotlight(nanobind::module_& m);
void BindTiming(nanobind::module_& m);

}  // namespace priwo::bindings

#endif  // PRIWO_BINDINGS_BINDINGS_HPP_
