// Copyright 2026 The priwo Authors
//
// TEMPO/TEMPO2 pulsar ephemerides (*.par). A par file is kept line by line:
// parameters ("NAME [selector] VALUE [FIT [ERROR]] [extra...]"), comments
// and blank lines. Values keep the text they were written with, and a
// parameter that is read and not changed is written back exactly, so a file
// round-trips byte for byte. Jump and noise parameters (JUMP, EFAC, T2EQUAD,
// ECORR, ...) may carry a selector, such as "-fe L-wide" or "MJD 50000
// 50100".

#ifndef PRIWO_TIMING_PARFILE_HPP_
#define PRIWO_TIMING_PARFILE_HPP_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "priwo/base/status.hpp"
#include "priwo/base/text.hpp"

namespace priwo::timing {

struct ParParam {
  std::string name;                   // As written; case is kept.
  std::vector<std::string> selector;  // Empty unless a jump/noise parameter.
  std::string value;                  // Exactly as written.
  std::optional<std::string> fit;     // The fit flag, as written.
  std::optional<std::string> error;   // The uncertainty, as written.
  std::vector<std::string> extra;     // Any further tokens.
  std::optional<std::string> raw;     // The line as read.

  // Compares the fields, not the raw text.
  bool SameFields(const ParParam& other) const;
};

enum class ParLineKind { kParam, kComment, kBlank };

struct ParLine {
  ParLineKind kind = ParLineKind::kParam;
  ParParam param;    // For kParam.
  std::string text;  // For kComment and kBlank, verbatim.
};

struct ParFile {
  std::vector<ParLine> lines;
  bool crlf = false;
  bool final_newline = true;
};

// True for parameters that take a selector before their value.
bool TakesSelector(std::string_view name);
// True for parameters whose values are split into an integer part and a
// fraction to keep their precision (F0 and epochs).
bool IsSplitKey(std::string_view name);

// Parses one parameter line.
ParParam ParseParam(std::string_view line);
// Formats a parameter: its raw text if its fields are unchanged.
std::string FormatParam(const ParParam& param);

StatusOr<ParFile> ParsePar(std::string_view text);
std::string FormatPar(const ParFile& file);

StatusOr<ParFile> ReadPar(const std::filesystem::path& path);
Status WritePar(const std::filesystem::path& path, const ParFile& file);

// The typed value of a parameter's text, for Python: text, integer, real, or
// a number split into an integer part and a fraction (stored as an Mjd).
using ParValue = std::variant<std::string, std::int64_t, double, Mjd>;
ParValue TypeParValue(std::string_view name, std::string_view text);
// The text for a typed value.
StatusOr<std::string> FormatParValue(const ParValue& value);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_PARFILE_HPP_
