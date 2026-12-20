// Copyright 2026 The priwo Authors
//
// PRESTO best-profile (*.bestprof) files, as written by prepfold
// (PRESTO src/prepfold_plot.c, write_bestprof).
//
// The header is kept entry by entry, as text, so every value keeps the
// digits it was written with; typed values are parsed from it. When a typed
// value changes, only its entry is reformatted, with PRESTO's printf
// formats. CRLF line endings are remembered.

#ifndef PRIWO_PRESTO_BESTPROF_HPP_
#define PRIWO_PRESTO_BESTPROF_HPP_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "priwo/base/status.hpp"
#include "priwo/base/text.hpp"

namespace priwo::presto {

// A value with its uncertainty, written as "value +/- error".
struct Measured {
  double value = 0.0;
  double error = 0.0;
};

// One "# key = value" header line.
struct BestprofEntry {
  std::string key;    // E.g. "P_topo (ms)".
  char sep = '=';     // '=', or '<' for Prob(Noise).
  std::string value;  // Exactly as written.

  bool operator==(const BestprofEntry&) const = default;
};

// The contents of a .bestprof file. Optional fields are written as "N/A".
struct Bestprof {
  // The header as read, entry by entry; empty for a new file.
  std::vector<BestprofEntry> entries;
  bool crlf = false;

  std::string filename;
  std::string candidate;
  std::string telescope;
  std::optional<Mjd> tepoch;
  std::optional<Mjd> bepoch;
  double tsamp = 0.0;
  std::int64_t nsamp = 0;
  double datamean = 0.0;
  double datastdv = 0.0;
  std::int64_t nbins = 0;
  double profmean = 0.0;
  double profstdv = 0.0;
  double redchisqr = 0.0;
  double prob = 0.0;                // Prob(Noise).
  double sigma = 0.0;               // Equivalent Gaussian significance.
  std::optional<double> dm;         // Written only when present (nsub > 1).
  std::optional<Measured> ptopo;    // ms
  std::optional<Measured> pdtopo;   // s/s
  std::optional<Measured> pddtopo;  // s/s^2
  std::optional<Measured> pbary;
  std::optional<Measured> pdbary;
  std::optional<Measured> pddbary;
  std::optional<double> porb;
  std::optional<double> asinibyc;
  std::optional<double> eccentricity;
  std::optional<double> w;
  std::optional<double> tperi;
  std::vector<double> profile;
};

StatusOr<Bestprof> ParseBestprof(std::string_view text);
StatusOr<std::string> FormatBestprof(const Bestprof& bestprof);

StatusOr<Bestprof> ReadBestprof(const std::filesystem::path& path);
Status WriteBestprof(const std::filesystem::path& path,
                     const Bestprof& bestprof);

}  // namespace priwo::presto

#endif  // PRIWO_PRESTO_BESTPROF_HPP_
