// Copyright 2026 The priwo Authors
//
// TEMPO/TEMPO2 pulsar ephemerides (*.par). Each line is "KEY VALUE [FIT]
// [ERROR]"; noise and jump parameters (JUMP, EFAC, T2EQUAD, ECORR, ...) may
// carry a selector first, such as "-fe L-wide" or "MJD 50000 50100".
// Parameters that need more than float64 precision (F0 and epochs) are kept
// as an integer part and a fraction.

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

// Text, integer, real, or a high-precision number split into an integer
// part and a fraction (stored as an Mjd).
using ParValue = std::variant<std::string, std::int64_t, double, Mjd>;

struct ParParam {
  std::string key;
  std::vector<std::string> selector;  // Empty unless a jump/noise parameter.
  ParValue value;
  std::optional<std::int64_t> fit;
  std::optional<double> error;
};

// True for keys that may take a selector (JUMP, EFAC, ...).
bool TakesSelector(std::string_view key);
// True for keys whose numbers are split to keep their precision.
bool IsSplitKey(std::string_view key);

StatusOr<std::vector<ParParam>> ParsePar(std::string_view text);
StatusOr<std::string> FormatPar(const std::vector<ParParam>& params);

StatusOr<std::vector<ParParam>> ReadPar(const std::filesystem::path& path);
Status WritePar(const std::filesystem::path& path,
                const std::vector<ParParam>& params);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_PARFILE_HPP_
