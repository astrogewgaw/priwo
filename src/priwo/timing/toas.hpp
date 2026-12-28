// Copyright 2026 The priwo Authors
//
// Times of arrival (*.tim) in the TEMPO2 ("FORMAT 1"), Princeton, Parkes and
// ITOA formats, as described in TEMPO's toa.txt. Every line is kept: TOAs,
// commands (FORMAT, MODE, JUMP, INCLUDE, ...), comments and blank lines.
// Line types are told apart as in PINT (pint/toa.py, _toa_format), except that
// after "FORMAT 1" a line is never taken for a Princeton or Parkes TOA. A TOA
// that is read and not changed is written back exactly; a changed TOA is
// formatted afresh, so a file round-trips byte for byte.

#ifndef PRIWO_TIMING_TOAS_HPP_
#define PRIWO_TIMING_TOAS_HPP_

#include <cstddef>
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
  double error = 0.0;           // Microseconds.
  std::string obs;              // Observatory code.
  std::optional<double> dm;     // DM correction (Princeton, ITOA).
  std::optional<double> phase;  // Phase offset (Parkes).
  std::vector<std::pair<std::string, std::string>> flags;  // TEMPO2, no '-'.
  std::size_t decimals = 0;        // Digits written after the point.
  std::optional<std::string> raw;  // The line as read.

  // Compares the fields, not the raw text.
  bool SameFields(const Toa& other) const;
};

enum class ToaLineKind { kToa, kCommand, kComment, kBlank };

struct ToaLine {
  ToaLineKind kind = ToaLineKind::kToa;
  Toa toa;           // For kToa.
  std::string text;  // For the others, verbatim.
};

struct ToaFile {
  std::vector<ToaLine> lines;
  bool crlf = false;
  bool final_newline = true;
};

// Parses one TOA line in a known format.
StatusOr<Toa> ParseToa(std::string_view line, ToaFormat format);
// Formats a TOA: its raw text if its fields are unchanged.
StatusOr<std::string> FormatToa(const Toa& toa);

StatusOr<ToaFile> ParseToas(std::string_view text);
StatusOr<std::string> FormatToas(const ToaFile& file);

StatusOr<ToaFile> ReadToas(const std::filesystem::path& path);
Status WriteToas(const std::filesystem::path& path, const ToaFile& file);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_TOAS_HPP_
