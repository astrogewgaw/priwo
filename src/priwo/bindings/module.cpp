// Copyright 2026 The priwo Authors
//
// The priwo._priwo extension module. priwo/__init__.py re-exports it and
// registers its submodules, so that `import priwo.timing` works.

#include <nanobind/nanobind.h>

#include "priwo/bindings/bindings.hpp"

namespace nb = nanobind;

// The macro expands to code that bugprone-signed-bitwise flags.
NB_MODULE(_priwo, m) {  // NOLINT(bugprone-signed-bitwise)
  m.doc() = "I/O for common pulsar data formats, implemented in C++.";
  nb::module_ bits = m.def_submodule(
      "bits", "Packing and unpacking of 1-, 2- and 4-bit samples.");
  priwo::bindings::BindBits(bits);
  nb::module_ sigproc =
      m.def_submodule("sigproc", "Reads and writes the formats of SIGPROC.");
  priwo::bindings::BindSigproc(sigproc);
  nb::module_ presto =
      m.def_submodule("presto", "Reads and writes the formats of PRESTO.");
  priwo::bindings::BindPresto(presto);
  nb::module_ timing = m.def_submodule(
      "timing", "Reads and writes the formats of TEMPO, TEMPO2 and PINT.");
  priwo::bindings::BindTiming(timing);
  nb::module_ gmrt =
      m.def_submodule("gmrt", "Reads GMRT raw data and its headers.");
  priwo::bindings::BindGmrt(gmrt);
  nb::module_ guppi = m.def_submodule("guppi", "Reads GUPPI raw data.");
  priwo::bindings::BindGuppi(guppi);
  nb::module_ spotlight =
      m.def_submodule("spotlight", "Reads SPOTLIGHT headers.");
  priwo::bindings::BindSpotlight(spotlight);
}
