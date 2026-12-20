// Copyright 2026 The priwo Authors
//
// TEMPO polynomial ephemerides (*.polycos), as described in TEMPO's
// tz-polyco.txt. Each block is a two-line header followed by ceil(ncoeff/3)
// lines of coefficients. A block that is read and not changed is written
// back exactly as it was; a changed block is written in TEMPO's layout.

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
  std::optional<double> doppler;  // A fraction; the file stores 1e4 times it.
  std::optional<double> log10rms;
  Mjd refphz;  // Reference phase, split into integer turns and a fraction.
  double f0 = 0.0;
  std::string obs;            // Site code.
  std::int64_t dataspan = 0;  // Minutes.
  double obsfreq = 0.0;       // MHz.
  std::optional<double> binphz;
  std::optional<double> binfreq;
  std::vector<double> coeffs;
  // The block's lines as read; empty for a new block.
  std::vector<std::string> raw;

  // Compares the values, not the raw text.
  bool SameValues(const Polyco& other) const;
};

struct PolycoFile {
  std::vector<Polyco> blocks;
  bool crlf = false;
  bool final_newline = true;
};

StatusOr<PolycoFile> ParsePolycos(std::string_view text);
StatusOr<std::string> FormatPolycos(const PolycoFile& file);

StatusOr<PolycoFile> ReadPolycos(const std::filesystem::path& path);
Status WritePolycos(const std::filesystem::path& path, const PolycoFile& file);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_POLYCOS_HPP_
