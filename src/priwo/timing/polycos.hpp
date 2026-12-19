// Copyright 2026 The priwo Authors
//
// TEMPO polynomial ephemerides (*.polycos), as described in TEMPO's
// tz-polyco.txt. Each block is a two-line header followed by ceil(ncoeff/3)
// lines of coefficients. The writer reproduces TEMPO's column layout.

#ifndef PRIWO_TIMING_POLYCOS_HPP_
#define PRIWO_TIMING_POLYCOS_HPP_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "priwo/base/status.hpp"
#include "priwo/base/text.hpp"

namespace priwo::timing {

struct Polyco {
  std::string psr;
  std::string date;  // dd-mmm-yy
  std::string utc;   // hhmmss.ss, kept as text.
  Mjd tmid;
  double dm = 0.0;
  std::optional<double> doppler;  // As written: in units of 1e-4.
  std::optional<double> log10rms;
  double refphz = 0.0;
  double f0 = 0.0;
  std::string obs;            // Site code: a number or letters.
  std::int64_t dataspan = 0;  // Minutes.
  std::int64_t ncoeff = 0;
  double obsfreq = 0.0;  // MHz.
  std::optional<double> binphz;
  std::vector<double> coeffs;
};

StatusOr<std::vector<Polyco>> ParsePolycos(std::string_view text);
StatusOr<std::string> FormatPolycos(const std::vector<Polyco>& polycos);

StatusOr<std::vector<Polyco>> ReadPolycos(const std::filesystem::path& path);
Status WritePolycos(const std::filesystem::path& path,
                    const std::vector<Polyco>& polycos);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_POLYCOS_HPP_
