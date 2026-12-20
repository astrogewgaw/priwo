// Copyright 2026 The priwo Authors

#include "priwo/timing/parfile.hpp"

#include <algorithm>
#include <array>
#include <cctype>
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

// As in Rust's priwo (timing/par.rs, is_mask).
constexpr std::array<std::string_view, 13> kSelectorKeys = {
    "JUMP",    "EFAC", "EQUAD", "T2EFAC", "T2EQUAD", "ECORR",   "T2ECORR",
    "TNECORR", "TNEF", "TNEQ",  "DMJUMP", "DMEFAC",  "DMEQUAD",
};

template <std::size_t size>
bool Contains(const std::array<std::string_view, size>& keys,
              std::string_view key) {
  for (std::string_view entry : keys) {
    if (entry == key) return true;
  }
  return false;
}

bool IsNumber(std::string_view text) { return ParseDouble(text, "").ok(); }

bool IsDigits(std::string_view text) {
  if (text.empty()) return false;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
  }
  return true;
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

}  // namespace

bool TakesSelector(std::string_view name) {
  const std::string upper = ToUpper(name);
  if (Contains(kSelectorKeys, upper)) return true;
  return upper.starts_with("FD") && upper.ends_with("JUMP");
}

bool IsSplitKey(std::string_view name) {
  if (Contains(kSplitKeys, name)) return true;
  for (std::string_view prefix : kSplitPrefixes) {
    if (name.starts_with(prefix)) return true;
  }
  return false;
}

bool ParParam::SameFields(const ParParam& other) const {
  return name == other.name && selector == other.selector &&
         value == other.value && fit == other.fit && error == other.error &&
         extra == other.extra;
}

ParParam ParseParam(std::string_view line) {
  const std::vector<std::string_view> tokens = SplitWhitespace(line);
  ParParam param;
  param.raw = std::string(line);
  if (tokens.empty()) return param;
  param.name = std::string(tokens[0]);
  std::size_t next = 1;
  if (TakesSelector(param.name) && next < tokens.size()) {
    const std::string_view first = tokens[next];
    std::size_t count = 0;
    if (first.starts_with('-') && !IsNumber(first)) {
      count = 2;
    } else {
      const std::string upper = ToUpper(first);
      if (upper == "MJD" || upper == "FREQ") count = 3;
      if (upper == "TEL" || upper == "NAME") count = 2;
    }
    count = std::min(count, tokens.size() - next);
    for (std::size_t i = 0; i < count; ++i) {
      param.selector.emplace_back(tokens[next + i]);
    }
    next += count;
  }
  if (next < tokens.size()) param.value = std::string(tokens[next++]);
  const std::size_t more = tokens.size() - next;
  if (more == 1) {
    const std::string_view token = tokens[next];
    if (token.size() == 1 && IsDigits(token)) {
      param.fit = std::string(token);
    } else {
      param.error = std::string(token);
    }
  } else if (more >= 2) {
    param.fit = std::string(tokens[next]);
    param.error = std::string(tokens[next + 1]);
    for (std::size_t i = next + 2; i < tokens.size(); ++i) {
      param.extra.emplace_back(tokens[i]);
    }
  }
  return param;
}

std::string FormatParam(const ParParam& param) {
  if (param.raw && ParseParam(*param.raw).SameFields(param)) {
    return *param.raw;
  }
  std::string head = param.name;
  for (const std::string& token : param.selector) head += " " + token;
  std::string line = Left(head, 15) + " " + Right(param.value, 25);
  if (param.fit) {
    line += " " + Right(*param.fit, 2);
  } else if (param.error) {
    line += "   ";
  }
  if (param.error) line += " " + Right(*param.error, 20);
  for (const std::string& token : param.extra) line += " " + token;
  return line;
}

StatusOr<ParFile> ParsePar(std::string_view text) {
  ParFile file;
  file.crlf = text.find("\r\n") != std::string_view::npos;
  file.final_newline = text.empty() || text.back() == '\n';
  for (std::string_view line : SplitLines(text)) {
    ParLine entry;
    std::string_view start = line;
    while (!start.empty() &&
           std::isspace(static_cast<unsigned char>(start.front())) != 0) {
      start.remove_prefix(1);
    }
    if (start.empty()) {
      entry.kind = ParLineKind::kBlank;
      entry.text = std::string(line);
    } else if (start.starts_with('#') || line == "C" ||
               line.starts_with("C ")) {
      entry.kind = ParLineKind::kComment;
      entry.text = std::string(line);
    } else {
      entry.param = ParseParam(line);
    }
    file.lines.push_back(std::move(entry));
  }
  return file;
}

std::string FormatPar(const ParFile& file) {
  const std::string eol = file.crlf ? "\r\n" : "\n";
  std::string out;
  for (std::size_t i = 0; i < file.lines.size(); ++i) {
    const ParLine& line = file.lines[i];
    out +=
        line.kind == ParLineKind::kParam ? FormatParam(line.param) : line.text;
    if (i + 1 < file.lines.size() || file.final_newline) out += eol;
  }
  return out;
}

StatusOr<ParFile> ReadPar(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParsePar(text);
}

Status WritePar(const std::filesystem::path& path, const ParFile& file) {
  return WriteWholeFile(path, FormatPar(file));
}

ParValue TypeParValue(std::string_view name, std::string_view text) {
  const std::string upper = ToUpper(name);
  if (Contains(kStringKeys, upper)) return std::string(text);
  if (Contains(kIntKeys, upper)) {
    const StatusOr<std::int64_t> integer = ParseInt(text, name);
    if (integer.ok()) return *integer;
  }
  if (IsSplitKey(upper)) {
    const StatusOr<Mjd> split = ParseMjd(text, name);
    if (split.ok()) return *split;
  }
  const StatusOr<double> real = ParseDouble(text, name);
  if (real.ok()) return *real;
  return std::string(text);
}

StatusOr<std::string> FormatParValue(const ParValue& value) {
  if (const auto* text = std::get_if<std::string>(&value)) {
    if (text->empty() || text->find_first_of(" \t\r\n") != std::string::npos) {
      return InvalidArgumentError(
          "PAR VALUES MUST BE NON-EMPTY WITHOUT SPACES. ABORT.");
    }
    return *text;
  }
  if (const auto* integer = std::get_if<std::int64_t>(&value)) {
    return StrFormat("%" PRId64, *integer);
  }
  if (const auto* real = std::get_if<double>(&value)) {
    return FormatShortest(*real);
  }
  const Mjd& split = std::get<Mjd>(value);
  if (!(split.frac >= 0.0 && split.frac < 1.0)) {
    return InvalidArgumentError("PAR FRACTIONS MUST BE IN [0, 1). ABORT.");
  }
  return FormatMjdShortest(split, 1);
}

}  // namespace priwo::timing
