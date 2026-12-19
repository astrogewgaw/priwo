// Copyright 2026 The priwo Authors
//
// Times of arrival (TOAs) in the TEMPO2 ("FORMAT 1"), Princeton, Parkes and
// ITOA formats, as described in TEMPO's toa.txt. Line types are recognised
// as in PINT (pint/toa.py, _toa_format): comment and command lines (MODE,
// FORMAT, INCLUDE, JUMP, ...) and blank lines are skipped.

#ifndef PRIWO_TIMING_TOAS_HPP_
#define PRIWO_TIMING_TOAS_HPP_

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/status.hpp"
#include "priwo/base/text.hpp"

namespace priwo::timing {

enum class ToaFormat { kTempo2, kPrinceton, kParkes, kItoa };

StatusOr<ToaFormat> ParseToaFormat(std::string_view name);
std::string_view ToaFormatName(ToaFormat format);

struct Toa {
  ToaFormat format = ToaFormat::kTempo2;
  std::string name;   // Data file or pulsar name; may be empty.
  double freq = 0.0;  // MHz.
  Mjd mjd;
  double error = 0.0;  // Microseconds.
  std::string obs;     // Observatory code.
  double dm = 0.0;     // DM correction (Princeton, ITOA).
  // TEMPO2 flags in file order, without the leading '-'.
  std::vector<std::pair<std::string, std::string>> flags;
};

// Parses TOAs. With `format` set, every TOA line is read in that format;
// otherwise each line's format is recognised from its layout, and a
// "FORMAT 1" command switches to TEMPO2 format.
StatusOr<std::vector<Toa>> ParseToas(std::string_view text,
                                     std::optional<ToaFormat> format);

// Formats TOAs, each in its own `format` unless `format` is set. A "FORMAT 1"
// line is written first when the TOAs are in TEMPO2 format; TEMPO2 cannot be
// mixed with the other formats.
StatusOr<std::string> FormatToas(const std::vector<Toa>& toas,
                                 std::optional<ToaFormat> format);

StatusOr<std::vector<Toa>> ReadToas(const std::filesystem::path& path,
                                    std::optional<ToaFormat> format);
Status WriteToas(const std::filesystem::path& path,
                 const std::vector<Toa>& toas, std::optional<ToaFormat> format);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_TOAS_HPP_
