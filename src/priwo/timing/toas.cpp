// Copyright 2026 The priwo Authors

#include "priwo/timing/toas.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"

namespace priwo::timing {
namespace {

// TEMPO/TEMPO2 commands that may appear in a TOA file (from PINT).
constexpr std::array<std::string_view, 25> kCommands = {
    "DITHER", "EFAC",    "EMAX",   "EMAP",  "EMIN", "EQUAD",  "FMAX",
    "FMIN",   "INCLUDE", "INFO",   "JUMP",  "MODE", "NOSKIP", "PHA1",
    "PHA2",   "PHASE",   "SEARCH", "SIGMA", "SIM",  "SKIP",   "TIME",
    "TRACK",  "ZAWGT",   "FORMAT", "END",
};

bool IsSpace(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

bool IsCommand(std::string_view line) {
  const std::vector<std::string_view> tokens = SplitWhitespace(line);
  if (tokens.empty()) return false;
  const std::string first = ToUpper(tokens[0]);
  for (std::string_view command : kCommands) {
    if (first == command) return true;
  }
  return false;
}

bool IsComment(std::string_view line) {
  return line.starts_with("C ") || line.starts_with("c ") ||
         line.starts_with('#') || line.starts_with("CC ") || line == "C";
}

bool IsPrinceton(std::string_view line) {
  if (line.size() < 2 || line[1] != ' ') return false;
  const char c = line[0];
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '@';
}

// The 0-based [start, end) slice of `line`, clamped to its length.
std::string_view Columns(std::string_view line, std::size_t start,
                         std::size_t end) {
  end = std::min(end, line.size());
  if (start >= end) return {};
  return line.substr(start, end - start);
}

std::size_t Decimals(std::string_view text) {
  text = Trim(text);
  const std::size_t dot = text.find('.');
  return dot == std::string_view::npos ? 0 : text.size() - dot - 1;
}

Status Bad(std::string_view what, std::string_view text) {
  return InvalidArgumentError("CANNOT PARSE " + ToUpper(what) + " \"" +
                              std::string(Trim(text)) + "\" IN TOA. ABORT.");
}

StatusOr<double> Number(std::string_view text, std::string_view what) {
  const StatusOr<double> value = ParseDouble(text, what);
  if (!value.ok()) return Bad(what, text);
  return *value;
}

StatusOr<std::optional<double>> OptionalNumber(std::string_view text,
                                               std::string_view what) {
  if (Trim(text).empty()) return std::optional<double>();
  PRIWO_ASSIGN_OR_RETURN(const double value, Number(text, what));
  return std::optional<double>(value);
}

Status SetMjd(Toa& toa, std::string_view text) {
  const StatusOr<Mjd> mjd = ParseMjd(text, "TOA");
  if (!mjd.ok()) return Bad("TOA", text);
  toa.mjd = *mjd;
  toa.decimals = Decimals(text);
  return OkStatus();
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

Status Fit(std::string_view text, std::size_t width, std::string_view what) {
  if (text.size() <= width) return OkStatus();
  return InvalidArgumentError(ToUpper(what) + " \"" + std::string(text) +
                              "\" IS WIDER THAN " + std::to_string(width) +
                              " COLUMNS. ABORT.");
}

// "ddddd.ffff" as an integer part right-aligned in `width` columns, the
// point, and 13 fraction digits.
StatusOr<std::string> FixedToa(const std::string& mjd, std::size_t width) {
  const std::size_t dot = mjd.find('.');
  const std::string day = mjd.substr(0, dot);
  std::string frac = dot == std::string::npos ? "" : mjd.substr(dot + 1);
  PRIWO_RETURN_IF_ERROR(Fit(day, width, "TOA"));
  frac = Left(frac.substr(0, std::min<std::size_t>(frac.size(), 13)), 13);
  return Right(day, width) + "." + frac;
}

}  // namespace

StatusOr<ToaFormat> ParseToaFormat(std::string_view name) {
  std::string lower(name);
  for (char& c : lower) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (lower == "tempo2") return ToaFormat::kTempo2;
  if (lower == "princeton") return ToaFormat::kPrinceton;
  if (lower == "parkes") return ToaFormat::kParkes;
  if (lower == "itoa") return ToaFormat::kItoa;
  return InvalidArgumentError("UNRECOGNISED TOA FORMAT \"" + std::string(name) +
                              "\". ABORT.");
}

std::string_view ToaFormatName(ToaFormat format) {
  switch (format) {
    case ToaFormat::kTempo2:
      return "tempo2";
    case ToaFormat::kPrinceton:
      return "princeton";
    case ToaFormat::kParkes:
      return "parkes";
    case ToaFormat::kItoa:
      return "itoa";
  }
  return "unknown";
}

bool Toa::SameFields(const Toa& other) const {
  return format == other.format && name == other.name && freq == other.freq &&
         mjd.day == other.mjd.day && mjd.frac == other.mjd.frac &&
         error == other.error && obs == other.obs && dm == other.dm &&
         phase == other.phase && flags == other.flags &&
         decimals == other.decimals;
}

StatusOr<Toa> ParseToa(std::string_view line, ToaFormat format) {
  Toa toa;
  toa.format = format;
  toa.raw = std::string(line);
  switch (format) {
    case ToaFormat::kPrinceton: {
      toa.obs = std::string(Columns(line, 0, 1));
      toa.name = std::string(Trim(Columns(line, 2, 15)));
      PRIWO_ASSIGN_OR_RETURN(toa.freq, Number(Columns(line, 15, 24), "freq"));
      PRIWO_RETURN_IF_ERROR(SetMjd(toa, Columns(line, 24, 44)));
      PRIWO_ASSIGN_OR_RETURN(toa.error,
                             Number(Columns(line, 44, 53), "uncertainty"));
      PRIWO_ASSIGN_OR_RETURN(toa.dm,
                             OptionalNumber(Columns(line, 68, 78), "DM"));
      break;
    }
    case ToaFormat::kParkes: {
      toa.name = std::string(Trim(Columns(line, 1, 25)));
      PRIWO_ASSIGN_OR_RETURN(toa.freq, Number(Columns(line, 25, 34), "freq"));
      PRIWO_RETURN_IF_ERROR(SetMjd(toa, Columns(line, 34, 55)));
      PRIWO_ASSIGN_OR_RETURN(toa.phase,
                             OptionalNumber(Columns(line, 55, 63), "phase"));
      PRIWO_ASSIGN_OR_RETURN(toa.error,
                             Number(Columns(line, 63, 71), "uncertainty"));
      toa.obs = std::string(Columns(line, 79, 80));
      break;
    }
    case ToaFormat::kItoa: {
      toa.name = std::string(Trim(Columns(line, 0, 9)));
      PRIWO_RETURN_IF_ERROR(SetMjd(toa, Columns(line, 9, 28)));
      PRIWO_ASSIGN_OR_RETURN(toa.error,
                             Number(Columns(line, 28, 34), "uncertainty"));
      PRIWO_ASSIGN_OR_RETURN(toa.freq, Number(Columns(line, 34, 45), "freq"));
      PRIWO_ASSIGN_OR_RETURN(toa.dm,
                             OptionalNumber(Columns(line, 45, 55), "DM"));
      toa.obs = std::string(Trim(Columns(line, 57, 59)));
      break;
    }
    case ToaFormat::kTempo2: {
      const std::vector<std::string_view> tokens = SplitWhitespace(line);
      if (tokens.size() < 5) {
        return InvalidArgumentError("A TEMPO2 TOA NEEDS AT LEAST 5 FIELDS: \"" +
                                    std::string(line) + "\". ABORT.");
      }
      toa.name = std::string(tokens[0]);
      PRIWO_ASSIGN_OR_RETURN(toa.freq, Number(tokens[1], "freq"));
      PRIWO_RETURN_IF_ERROR(SetMjd(toa, tokens[2]));
      PRIWO_ASSIGN_OR_RETURN(toa.error, Number(tokens[3], "uncertainty"));
      toa.obs = std::string(tokens[4]);
      for (std::size_t i = 5; i < tokens.size(); i += 2) {
        const std::string_view flag = tokens[i];
        if (flag.size() < 2 || flag[0] != '-' || ParseDouble(flag, "").ok()) {
          return InvalidArgumentError("EXPECTED A -FLAG, FOUND \"" +
                                      std::string(flag) + "\". ABORT.");
        }
        toa.flags.emplace_back(
            std::string(flag.substr(1)),
            i + 1 < tokens.size() ? std::string(tokens[i + 1]) : "");
      }
      break;
    }
  }
  return toa;
}

StatusOr<std::string> FormatToa(const Toa& toa) {
  if (toa.raw) {
    const StatusOr<Toa> original = ParseToa(*toa.raw, toa.format);
    if (original.ok() && original->SameFields(toa)) return *toa.raw;
  }
  if (!(toa.mjd.frac >= 0.0 && toa.mjd.frac < 1.0)) {
    return InvalidArgumentError("TOAMJDF MUST BE IN [0, 1). ABORT.");
  }
  const std::string mjd =
      FormatMjd(toa.mjd, std::max<int>(1, static_cast<int>(toa.decimals)));
  switch (toa.format) {
    case ToaFormat::kPrinceton: {
      PRIWO_RETURN_IF_ERROR(Fit(toa.obs, 1, "site"));
      if (toa.obs.empty()) {
        return InvalidArgumentError(
            "A PRINCETON TOA NEEDS A SITE CODE. ABORT.");
      }
      PRIWO_RETURN_IF_ERROR(Fit(toa.name, 13, "name"));
      PRIWO_RETURN_IF_ERROR(Fit(mjd, 20, "TOA"));
      std::string line = toa.obs + " " + Left(toa.name, 13) +
                         StrFormat("%9.3f", toa.freq) + Right(mjd, 20) +
                         StrFormat("%9.2f", toa.error);
      if (toa.dm) line += std::string(15, ' ') + StrFormat("%10.4f", *toa.dm);
      return line;
    }
    case ToaFormat::kParkes: {
      PRIWO_RETURN_IF_ERROR(Fit(toa.obs, 1, "site"));
      PRIWO_RETURN_IF_ERROR(Fit(toa.name, 24, "name"));
      PRIWO_ASSIGN_OR_RETURN(const std::string fixed, FixedToa(mjd, 7));
      return " " + Left(toa.name, 24) + StrFormat("%9.3f", toa.freq) + fixed +
             StrFormat("%8.2f%8.2f", toa.phase.value_or(0.0), toa.error) +
             std::string(8, ' ') + toa.obs;
    }
    case ToaFormat::kItoa: {
      PRIWO_RETURN_IF_ERROR(Fit(toa.obs, 2, "site"));
      PRIWO_RETURN_IF_ERROR(Fit(toa.name, 9, "name"));
      PRIWO_ASSIGN_OR_RETURN(const std::string fixed, FixedToa(mjd, 5));
      return Left(toa.name, 9) + fixed +
             StrFormat("%6.2f%11.4f%10.6f  ", toa.error, toa.freq,
                       toa.dm.value_or(0.0)) +
             Left(toa.obs, 2);
    }
    case ToaFormat::kTempo2: {
      if (toa.name.empty() || toa.obs.empty()) {
        return InvalidArgumentError(
            "TEMPO2 TOAS NEED A NAME AND A SITE. ABORT.");
      }
      std::string line = toa.name + StrFormat(" %.6f ", toa.freq) + mjd +
                         StrFormat(" %.3f ", toa.error) + toa.obs;
      for (const auto& [key, value] : toa.flags) {
        line += " -";
        line += key;
        line += ' ';
        line += value;
      }
      return line;
    }
  }
  return InvalidArgumentError("UNKNOWN TOA FORMAT. ABORT.");
}

StatusOr<ToaFile> ParseToas(std::string_view text) {
  ToaFile file;
  file.crlf = text.find("\r\n") != std::string_view::npos;
  file.final_newline = text.empty() || text.back() == '\n';
  bool tempo2 = false;
  for (std::string_view line : SplitLines(text)) {
    ToaLine entry;
    std::optional<ToaFormat> format;
    if (IsPrinceton(line)) {
      format = ToaFormat::kPrinceton;
    } else if (IsComment(line)) {
      entry.kind = ToaLineKind::kComment;
    } else if (IsCommand(line)) {
      entry.kind = ToaLineKind::kCommand;
      const std::vector<std::string_view> tokens = SplitWhitespace(line);
      if (ToUpper(tokens[0]) == "FORMAT") {
        tempo2 = tokens.size() > 1 && tokens[1] == "1";
      }
    } else if (Trim(line).empty()) {
      entry.kind = ToaLineKind::kBlank;
    } else if (line.starts_with(' ') && line.size() > 41 && line[41] == '.') {
      format = ToaFormat::kParkes;
    } else if (tempo2 || line.size() > 80) {
      format = ToaFormat::kTempo2;
    } else if (!IsSpace(line[0]) && line.size() > 14 && !IsSpace(line[1]) &&
               line[14] == '.') {
      format = ToaFormat::kItoa;
    } else {
      return InvalidArgumentError("CANNOT RECOGNISE TOA LINE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
    if (format) {
      PRIWO_ASSIGN_OR_RETURN(entry.toa, ParseToa(line, *format));
    } else {
      entry.text = std::string(line);
    }
    file.lines.push_back(std::move(entry));
  }
  return file;
}

StatusOr<std::string> FormatToas(const ToaFile& file) {
  const std::string eol = file.crlf ? "\r\n" : "\n";
  std::string out;
  for (std::size_t i = 0; i < file.lines.size(); ++i) {
    const ToaLine& line = file.lines[i];
    if (line.kind == ToaLineKind::kToa) {
      PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatToa(line.toa));
      out += text;
    } else {
      out += line.text;
    }
    if (i + 1 < file.lines.size() || file.final_newline) out += eol;
  }
  return out;
}

StatusOr<ToaFile> ReadToas(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseToas(text);
}

Status WriteToas(const std::filesystem::path& path, const ToaFile& file) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatToas(file));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::timing
