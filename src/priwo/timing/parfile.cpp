// Copyright 2026 The priwo Authors

#include "priwo/timing/parfile.hpp"

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/file.hpp"

namespace priwo::timing {
namespace {

constexpr std::array<std::string_view, 24> kStringKeys = {
    "PSR",
    "PSRJ",
    "PSRB",
    "NAME",
    "RAJ",
    "DECJ",
    "RA",
    "DEC",
    "EPHEM",
    "CLK",
    "CLOCK",
    "BINARY",
    "UNITS",
    "TIMEEPH",
    "T2CMETHOD",
    "TZRSITE",
    "DILATEFREQ",
    "PLANET_SHAPIRO",
    "CORRECT_TROPOSPHERE",
    "INFO",
    "FILE",
    "ECL",
    "TRACK",
    "NSITE",
};

constexpr std::array<std::string_view, 7> kIntKeys = {
    "NTOA", "NITS", "NPRNT", "IBOOT", "MODE", "EPHVER", "DMDATA",
};

constexpr std::array<std::string_view, 11> kSplitKeys = {
    "F0",   "PEPOCH", "POSEPOCH", "DMEPOCH", "TZRMJD",    "T0",
    "T0_2", "TASC",   "START",    "FINISH",  "WAVEEPOCH",
};

constexpr std::array<std::string_view, 6> kSplitPrefixes = {
    "GLEP_", "DMXR1_", "DMXR2_", "DMXEP_", "SWXR1_", "SWXR2_",
};

constexpr std::array<std::string_view, 15> kSelectorKeys = {
    "JUMP",    "EFAC",    "EQUAD",   "ECORR",  "T2EFAC",
    "T2EQUAD", "T2ECORR", "TNECORR", "TNEF",   "TNEQ",
    "DMEFAC",  "DMEQUAD", "DMJUMP",  "FDJUMP", "TNGLOBALEF",
};

template <std::size_t size>
bool Contains(const std::array<std::string_view, size>& keys,
              std::string_view key) {
  for (std::string_view entry : keys) {
    if (entry == key) return true;
  }
  return false;
}

bool IsFitFlag(std::string_view token) {
  return token.size() == 1 && token[0] >= '0' && token[0] <= '3';
}

std::string Join(const std::vector<std::string_view>& tokens,
                 std::size_t start) {
  std::string out;
  for (std::size_t i = start; i < tokens.size(); ++i) {
    if (!out.empty()) out += ' ';
    out += tokens[i];
  }
  return out;
}

// Types a value token for `key`.
ParValue TypeValue(std::string_view key, std::string_view token) {
  if (Contains(kStringKeys, key)) return std::string(token);
  if (Contains(kIntKeys, key)) {
    const StatusOr<std::int64_t> integer = ParseInt(token, key);
    if (integer.ok()) return *integer;
  }
  if (IsSplitKey(key)) {
    const StatusOr<Mjd> split = ParseMjd(token, key);
    if (split.ok()) return *split;
  }
  const StatusOr<double> real = ParseDouble(token, key);
  if (real.ok()) return *real;
  return std::string(token);
}

// Parses the optional "[FIT] [ERROR]" tokens. Returns false if they do not
// fit that pattern.
bool ParseTrailing(const std::vector<std::string_view>& tokens,
                   std::size_t start, ParParam& param) {
  const std::size_t count = tokens.size() - start;
  if (count == 0) return true;
  if (count == 1) {
    if (IsFitFlag(tokens[start])) {
      param.fit = tokens[start][0] - '0';
      return true;
    }
    const StatusOr<double> error = ParseDouble(tokens[start], param.key);
    if (!error.ok()) return false;
    param.error = *error;
    return true;
  }
  if (count == 2 && IsFitFlag(tokens[start])) {
    const StatusOr<double> error = ParseDouble(tokens[start + 1], param.key);
    if (!error.ok()) return false;
    param.fit = tokens[start][0] - '0';
    param.error = *error;
    return true;
  }
  return false;
}

// The number of selector tokens at the start of `tokens` for a jump/noise
// parameter: "-flag value", "MJD a b", "FREQ a b", "TEL x" or "NAME x".
std::size_t SelectorLength(const std::vector<std::string_view>& tokens) {
  if (tokens.size() < 2) return 0;
  const std::string first = ToUpper(tokens[1]);
  if (tokens[1].size() > 1 && tokens[1][0] == '-' &&
      !ParseDouble(tokens[1], "").ok()) {
    return 2;
  }
  if (first == "MJD" || first == "FREQ") return 3;
  if (first == "TEL" || first == "NAME") return 2;
  return 0;
}

StatusOr<ParParam> ParseLine(std::string_view line) {
  const std::vector<std::string_view> tokens = SplitWhitespace(line);
  ParParam param;
  param.key = std::string(tokens[0]);
  std::size_t next = 1;
  if (TakesSelector(param.key)) {
    const std::size_t length = SelectorLength(tokens);
    if (tokens.size() < 1 + length) {
      return InvalidArgumentError("INCOMPLETE SELECTOR IN PAR LINE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
    for (std::size_t i = 1; i < 1 + length; ++i) {
      param.selector.emplace_back(tokens[i]);
    }
    next += length;
  }
  if (next >= tokens.size()) {
    if (!param.selector.empty()) {
      return InvalidArgumentError("MISSING VALUE IN PAR LINE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
    param.value = std::string();
    return param;
  }
  param.value = TypeValue(param.key, tokens[next]);
  if (!ParseTrailing(tokens, next + 1, param)) {
    // Not "VALUE [FIT] [ERROR]": keep everything after the key as text.
    param.value = Join(tokens, next);
    param.fit.reset();
    param.error.reset();
  }
  return param;
}

std::string Left(std::string_view text, std::size_t width) {
  std::string out(text);
  if (out.size() < width) out.resize(width, ' ');
  return out;
}

std::string Right(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(width - text.size(), ' ') + std::string(text);
}

StatusOr<std::string> FormatValue(const ParParam& param) {
  if (const auto* text = std::get_if<std::string>(&param.value)) {
    if (text->find('\n') != std::string::npos) {
      return InvalidArgumentError("NEWLINE IN VALUE OF \"" + param.key +
                                  "\". ABORT.");
    }
    return *text;
  }
  if (const auto* integer = std::get_if<std::int64_t>(&param.value)) {
    return StrFormat("%" PRId64, *integer);
  }
  if (const auto* real = std::get_if<double>(&param.value)) {
    return FormatShortest(*real);
  }
  const Mjd& split = std::get<Mjd>(param.value);
  if (!(split.frac >= 0.0 && split.frac < 1.0)) {
    return InvalidArgumentError("FRACTION OF \"" + param.key +
                                "\" MUST BE IN [0, 1). ABORT.");
  }
  return FormatMjdShortest(split, 1);
}

}  // namespace

bool TakesSelector(std::string_view key) {
  return Contains(kSelectorKeys, key);
}

bool IsSplitKey(std::string_view key) {
  if (Contains(kSplitKeys, key)) return true;
  for (std::string_view prefix : kSplitPrefixes) {
    if (key.starts_with(prefix)) return true;
  }
  return false;
}

StatusOr<std::vector<ParParam>> ParsePar(std::string_view text) {
  std::vector<ParParam> params;
  for (std::string_view line : SplitLines(text)) {
    const std::string_view trimmed = Trim(line);
    if (trimmed.empty() || trimmed.starts_with('#') ||
        trimmed.starts_with("C ")) {
      continue;
    }
    PRIWO_ASSIGN_OR_RETURN(ParParam param, ParseLine(trimmed));
    params.push_back(std::move(param));
  }
  return params;
}

StatusOr<std::string> FormatPar(const std::vector<ParParam>& params) {
  std::string out;
  for (const ParParam& param : params) {
    if (param.key.empty() ||
        param.key.find_first_of(" \t\n") != std::string::npos) {
      return InvalidArgumentError("INVALID PAR KEY \"" + param.key +
                                  "\". ABORT.");
    }
    PRIWO_ASSIGN_OR_RETURN(const std::string value, FormatValue(param));
    std::string head = param.key;
    for (const std::string& token : param.selector) head += " " + token;
    std::string line = Left(head, 12) + " " + Right(value, 24);
    if (const std::optional<std::int64_t>& fit = param.fit) {
      line += StrFormat("  %" PRId64, fit.value());
    }
    if (const std::optional<double>& error = param.error) {
      line += "  " + Right(FormatShortest(error.value()), 20);
    }
    while (!line.empty() && line.back() == ' ') line.pop_back();
    out += line;
    out += '\n';
  }
  return out;
}

StatusOr<std::vector<ParParam>> ReadPar(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParsePar(text);
}

Status WritePar(const std::filesystem::path& path,
                const std::vector<ParParam>& params) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatPar(params));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::timing
