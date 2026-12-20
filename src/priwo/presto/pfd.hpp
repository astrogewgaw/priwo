// Copyright 2026 The priwo Authors
//
// PRESTO folded data (*.pfd) files, as written by prepfold.
//
// Layout (PRESTO src/prepfold_utils.c, write_prepfoldinfo): 12 int32 counts,
// four length-prefixed strings, RA and DEC as 16-byte NUL-padded strings,
// 9 doubles, three (float power, float filler, 3 doubles) blocks for the
// topocentric, barycentric and folding periods, 7 orbital doubles, then the
// arrays dms, periods, pdots, profiles (npart x nsub x nbins) and statistics
// (npart x nsub x 7), all float64. The byte order is not recorded; it is
// sniffed from the leading counts.
//
// Older files have no RA/DEC strings; they read with ra = dec = "Unknown",
// and are written back in that layout. The 4 bytes of struct padding after
// each power, and the bytes after the NUL in RA/DEC, are kept, so a file
// round-trips byte for byte.

#ifndef PRIWO_PRESTO_PFD_HPP_
#define PRIWO_PRESTO_PFD_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

#include "priwo/base/endian.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/status.hpp"

namespace priwo::presto {

// A best-fit or folding (power, p, pd, pdd) block. For the folding block the
// three values are f, fd and fdd instead.
struct PfdPeriods {
  double power = 0.0;         // Stored as float32.
  std::array<char, 4> pad{};  // The struct padding after the power.
  double p = 0.0;
  double pd = 0.0;
  double pdd = 0.0;
};

struct PfdOrbit {
  double p = 0.0;   // Orbital period (s).
  double e = 0.0;   // Eccentricity.
  double x = 0.0;   // Projected semi-major axis (lt-s).
  double w = 0.0;   // Longitude of periapsis (deg).
  double t = 0.0;   // Time since periastron (s).
  double pd = 0.0;  // Orbital period derivative (s/yr).
  double wd = 0.0;  // Advance of periapsis (deg/yr).
};

// Everything in a .pfd file except the arrays.
struct PfdHeader {
  std::int32_t ndms = 0;
  std::int32_t nperiods = 0;
  std::int32_t npdots = 0;
  std::int32_t nsub = 0;
  std::int32_t npart = 0;
  std::int32_t nbins = 0;
  std::int32_t nchan = 0;
  std::int32_t pstep = 0;
  std::int32_t pdstep = 0;
  std::int32_t dmstep = 0;
  std::int32_t ndmfact = 0;
  std::int32_t npfact = 0;
  std::string filename;
  std::string candname;
  std::string telescope;
  std::string pgdev;
  std::string ra;                  // "Unknown" for a file without a position.
  std::string dec;                 // "Unknown" for a file without a position.
  std::array<char, 16> ra_raw{};   // The 16 bytes of RA as read.
  std::array<char, 16> dec_raw{};  // The 16 bytes of DEC as read.
  double tsamp = 0.0;
  double start_t = 0.0;
  double end_t = 0.0;
  double tepoch = 0.0;
  double bepoch = 0.0;
  double avgvoverc = 0.0;
  double lofreq = 0.0;
  double chanwid = 0.0;
  double bestdm = 0.0;
  PfdPeriods topo;
  PfdPeriods bary;
  PfdPeriods fold;  // p/pd/pdd hold f/fd/fdd.
  PfdOrbit orbital;
  Endian endian = Endian::kLittle;

  std::size_t NumProfileValues() const;
  std::size_t NumStatValues() const;
};

// Reads the header, leaving `file` at the start of the arrays.
StatusOr<PfdHeader> ReadPfdHeader(InputFile& file);

// Reads the next `out.size()` doubles into `out`, in native order.
Status ReadPfdArray(InputFile& file, Endian endian, std::span<double> out);

// The arrays of a .pfd file, contiguous and in native byte order.
struct PfdArrays {
  std::span<const double> dms;
  std::span<const double> periods;
  std::span<const double> pdots;
  std::span<const double> profs;
  std::span<const double> stats;
};

// Writes a .pfd file atomically, after checking every length.
Status WritePfd(const std::filesystem::path& path, const PfdHeader& header,
                const PfdArrays& arrays);

}  // namespace priwo::presto

#endif  // PRIWO_PRESTO_PFD_HPP_
