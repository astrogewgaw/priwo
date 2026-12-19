// Copyright 2026 The priwo Authors

#include "priwo/timing/toas.hpp"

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

enum class LineType { kToa, kComment, kCommand, kBlank, kUnknown };

bool IsSiteChar(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '@';
}

bool IsSpace(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

// Classifies a line like PINT's _toa_format. `tempo2` is set after a
// "FORMAT 1" command.
LineType Classify(std::string_view line, bool tempo2, ToaFormat& format) {
  if (line.starts_with("C ") || line.starts_with('#') ||
      line.starts_with("CC ")) {
    return LineType::kComment;
  }
  if (Trim(line).empty()) return LineType::kBlank;
  const std::string upper = ToUpper(Trim(line));
  for (std::string_view command : kCommands) {
    if (std::string_view(upper).starts_with(command)) return LineType::kCommand;
  }
  // After "FORMAT 1", TEMPO2 reads every other line as a TEMPO2 TOA.
  if (tempo2) {
    format = ToaFormat::kTempo2;
    return LineType::kToa;
  }
  if (line.size() >= 2 && IsSiteChar(line[0]) && line[1] == ' ') {
    format = ToaFormat::kPrinceton;
    return LineType::kToa;
  }
  if (line[0] == ' ' && line.size() > 41 && line[41] == '.') {
    format = ToaFormat::kParkes;
    return LineType::kToa;
  }
  if (line.size() > 80) {
    format = ToaFormat::kTempo2;
    return LineType::kToa;
  }
  if (line.size() > 14 && !IsSpace(line[0]) && !IsSpace(line[1]) &&
      line[14] == '.') {
    format = ToaFormat::kItoa;
    return LineType::kToa;
  }
  return LineType::kUnknown;
}

// The 0-based [start, start + length) slice of `line`, or "" past its end.
std::string_view Columns(std::string_view line, std::size_t start,
                         std::size_t length) {
  if (start >= line.size()) return {};
  return line.substr(start, length);
}

Status BadToa(std::string_view line, std::string_view format) {
  return InvalidArgumentError("NOT A VALID " + ToUpper(format) + " TOA: \"" +
                              std::string(line) + "\". ABORT.");
}

StatusOr<double> OptionalDouble(std::string_view text, std::string_view what) {
  if (Trim(text).empty()) return 0.0;
  return ParseDouble(text, what);
}

StatusOr<Toa> ParseTempo2(std::string_view line) {
  const std::vector<std::string_view> fields = SplitWhitespace(line);
  if (fields.size() < 5) return BadToa(line, "TEMPO2");
  Toa toa;
  toa.format = ToaFormat::kTempo2;
  toa.name = std::string(fields[0]);
  PRIWO_ASSIGN_OR_RETURN(toa.freq, ParseDouble(fields[1], "frequency"));
  PRIWO_ASSIGN_OR_RETURN(toa.mjd, ParseMjd(fields[2], "TOA"));
  PRIWO_ASSIGN_OR_RETURN(toa.error, ParseDouble(fields[3], "TOA error"));
  toa.obs = std::string(fields[4]);
  if ((fields.size() - 5) % 2 != 0) {
    return InvalidArgumentError("FLAGS AND VALUES MUST COME IN PAIRS: \"" +
                                std::string(line) + "\". ABORT.");
  }
  for (std::size_t i = 5; i < fields.size(); i += 2) {
    if (fields[i].size() < 2 || fields[i][0] != '-') {
      return InvalidArgumentError("INVALID FLAG \"" + std::string(fields[i]) +
                                  "\" IN TEMPO2 TOA. ABORT.");
    }
    toa.flags.emplace_back(std::string(fields[i].substr(1)),
                           std::string(fields[i + 1]));
  }
  return toa;
}

StatusOr<Toa> ParsePrinceton(std::string_view line) {
  Toa toa;
  toa.format = ToaFormat::kPrinceton;
  if (line.size() < 44) return BadToa(line, "Princeton");
  toa.obs = std::string(line.substr(0, 1));
  toa.name = std::string(Trim(Columns(line, 2, 13)));
  PRIWO_ASSIGN_OR_RETURN(toa.freq,
                         ParseDouble(Columns(line, 15, 9), "frequency"));
  PRIWO_ASSIGN_OR_RETURN(toa.mjd, ParseMjd(Columns(line, 24, 20), "TOA"));
  PRIWO_ASSIGN_OR_RETURN(toa.error,
                         ParseDouble(Columns(line, 44, 9), "TOA error"));
  PRIWO_ASSIGN_OR_RETURN(
      toa.dm, OptionalDouble(Columns(line, 68, 10), "DM correction"));
  return toa;
}

StatusOr<Toa> ParseParkes(std::string_view line) {
  Toa toa;
  toa.format = ToaFormat::kParkes;
  if (line.size() < 80) return BadToa(line, "Parkes");
  toa.name = std::string(Trim(Columns(line, 1, 24)));
  PRIWO_ASSIGN_OR_RETURN(toa.freq,
                         ParseDouble(Columns(line, 25, 9), "frequency"));
  PRIWO_ASSIGN_OR_RETURN(toa.mjd, ParseMjd(Columns(line, 34, 21), "TOA"));
  PRIWO_ASSIGN_OR_RETURN(const double phase,
                         OptionalDouble(Columns(line, 55, 8), "phase offset"));
  if (phase != 0.0) {
    return InvalidArgumentError(
        "PARKES TOAS WITH A PHASE OFFSET ARE NOT SUPPORTED. ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(toa.error,
                         ParseDouble(Columns(line, 63, 8), "TOA error"));
  toa.obs = std::string(Columns(line, 79, 1));
  return toa;
}

StatusOr<Toa> ParseItoa(std::string_view line) {
  Toa toa;
  toa.format = ToaFormat::kItoa;
  if (line.size() < 59) return BadToa(line, "ITOA");
  toa.name = std::string(Trim(Columns(line, 0, 9)));
  PRIWO_ASSIGN_OR_RETURN(toa.mjd, ParseMjd(Columns(line, 9, 19), "TOA"));
  PRIWO_ASSIGN_OR_RETURN(toa.error,
                         ParseDouble(Columns(line, 28, 6), "TOA error"));
  PRIWO_ASSIGN_OR_RETURN(toa.freq,
                         ParseDouble(Columns(line, 34, 11), "frequency"));
  PRIWO_ASSIGN_OR_RETURN(
      toa.dm, OptionalDouble(Columns(line, 45, 10), "DM correction"));
  toa.obs = std::string(Trim(Columns(line, 57, 2)));
  return toa;
}

StatusOr<Toa> ParseLine(std::string_view line, ToaFormat format) {
  switch (format) {
    case ToaFormat::kTempo2:
      return ParseTempo2(line);
    case ToaFormat::kPrinceton:
      return ParsePrinceton(line);
    case ToaFormat::kParkes:
      return ParseParkes(line);
    case ToaFormat::kItoa:
      return ParseItoa(line);
  }
  return BadToa(line, "unknown");
}

// Formats `value` with the fewest decimals (at least `min_decimals`) that
// read back as the same double, right-aligned in `width` columns.
std::string Shortest(double value, int min_decimals, int width) {
  for (int decimals = min_decimals; decimals < 17; ++decimals) {
    const std::string text = StrFormat("%*.*f", width, decimals, value);
    const StatusOr<double> back = ParseDouble(text, "");
    if (back.ok() && *back == value) return text;
  }
  return StrFormat("%*.17g", width, value);
}

std::string Fit(std::string_view text, std::size_t width) {
  std::string out(text.substr(0, width));
  out.resize(width, ' ');
  return out;
}

std::string Right(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(width - text.size(), ' ') + std::string(text);
}

Status CheckToken(const std::string& text, std::string_view what) {
  if (text.empty() || text.find_first_of(" \t\n") != std::string::npos) {
    return InvalidArgumentError(std::string(what) +
                                " MUST BE NON-EMPTY WITHOUT SPACES. ABORT.");
  }
  return OkStatus();
}

StatusOr<std::string> FormatLine(const Toa& toa, ToaFormat format) {
  if (!(toa.mjd.frac >= 0.0 && toa.mjd.frac < 1.0)) {
    return InvalidArgumentError("TOAMJDF MUST BE IN [0, 1). ABORT.");
  }
  switch (format) {
    case ToaFormat::kTempo2: {
      // TEMPO2 needs a name; PINT writes "unknown" when there is none.
      const std::string name = toa.name.empty() ? "unknown" : toa.name;
      PRIWO_RETURN_IF_ERROR(CheckToken(name, "TEMPO2 TOA NAME"));
      PRIWO_RETURN_IF_ERROR(CheckToken(toa.obs, "TOA OBSERVATORY"));
      std::string line = name + StrFormat(" %.6f ", toa.freq) +
                         FormatMjd(toa.mjd, 15) + " " +
                         Shortest(toa.error, 3, 7) + "  " + toa.obs;
      bool has_dm = false;
      for (const auto& [key, value] : toa.flags) {
        PRIWO_RETURN_IF_ERROR(CheckToken(key, "TEMPO2 FLAG"));
        PRIWO_RETURN_IF_ERROR(CheckToken(value, "TEMPO2 FLAG VALUE"));
        has_dm = has_dm || key == "dm";
        line += &key == &toa.flags.front().first ? "  -" : " -";
        line += key;
        line += ' ';
        line += value;
      }
      if (toa.dm != 0.0 && !has_dm) line += StrFormat(" -dm %.4f", toa.dm);
      return line;
    }
    case ToaFormat::kPrinceton: {
      if (toa.obs.size() != 1) {
        return InvalidArgumentError(
            "PRINCETON TOAS NEED A ONE-CHARACTER OBSERVATORY CODE. ABORT.");
      }
      std::string line =
          toa.obs + " " + Fit(toa.name, 13) + StrFormat("%9.3f", toa.freq) +
          Right(FormatMjd(toa.mjd, 13), 20) + StrFormat("%9.2f", toa.error);
      if (toa.dm != 0.0) {
        line += std::string(15, ' ') + StrFormat("%10.4f", toa.dm);
      }
      return line;
    }
    case ToaFormat::kParkes: {
      if (toa.obs.size() != 1) {
        return InvalidArgumentError(
            "PARKES TOAS NEED A ONE-CHARACTER OBSERVATORY CODE. ABORT.");
      }
      if (toa.dm != 0.0) {
        return InvalidArgumentError(
            "PARKES TOAS CANNOT HOLD A DM CORRECTION. ABORT.");
      }
      return " " + Fit(toa.name, 24) + StrFormat("%9.3f", toa.freq) +
             Right(FormatMjd(toa.mjd, 13), 21) + StrFormat("%8.2f", 0.0) +
             Shortest(toa.error, 1, 8) + std::string(8, ' ') + toa.obs;
    }
    case ToaFormat::kItoa: {
      if (toa.obs.empty() || toa.obs.size() > 2) {
        return InvalidArgumentError(
            "ITOA TOAS NEED A TWO-CHARACTER OBSERVATORY CODE. ABORT.");
      }
      return Fit(toa.name.empty() ? "XX" : toa.name, 9) +
             Right(FormatMjd(toa.mjd, 13), 19) +
             StrFormat("%6.2f%11.4f%10.6f  ", toa.error, toa.freq, toa.dm) +
             toa.obs;
    }
  }
  return InvalidArgumentError("UNKNOWN TOA FORMAT. ABORT.");
}

}  // namespace

StatusOr<ToaFormat> ParseToaFormat(std::string_view name) {
  const std::string lower = [&] {
    std::string out(name);
    for (char& c : out) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
  }();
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

StatusOr<std::vector<Toa>> ParseToas(std::string_view text,
                                     std::optional<ToaFormat> format) {
  std::vector<Toa> toas;
  bool tempo2 = format == ToaFormat::kTempo2;
  for (std::string_view line : SplitLines(text)) {
    ToaFormat detected = ToaFormat::kTempo2;
    const LineType type = Classify(line, tempo2, detected);
    if (type == LineType::kCommand) {
      const std::vector<std::string_view> fields = SplitWhitespace(line);
      if (fields.size() >= 2 && ToUpper(fields[0]) == "FORMAT" &&
          fields[1] == "1") {
        tempo2 = true;
      }
      continue;
    }
    if (type == LineType::kComment || type == LineType::kBlank) continue;
    // A forced format reads every line that is not a comment, a command or
    // blank as a TOA in that format.
    if (format.has_value()) {
      PRIWO_ASSIGN_OR_RETURN(Toa toa, ParseLine(line, *format));
      toas.push_back(std::move(toa));
      continue;
    }
    if (type == LineType::kUnknown) {
      return InvalidArgumentError("CANNOT RECOGNISE TOA LINE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
    PRIWO_ASSIGN_OR_RETURN(Toa toa, ParseLine(line, detected));
    toas.push_back(std::move(toa));
  }
  return toas;
}

StatusOr<std::string> FormatToas(const std::vector<Toa>& toas,
                                 std::optional<ToaFormat> format) {
  bool any_tempo2 = false;
  bool any_other = false;
  for (const Toa& toa : toas) {
    const ToaFormat used = format.value_or(toa.format);
    any_tempo2 = any_tempo2 || used == ToaFormat::kTempo2;
    any_other = any_other || used != ToaFormat::kTempo2;
  }
  if (any_tempo2 && any_other) {
    return InvalidArgumentError(
        "CANNOT MIX TEMPO2 AND OTHER TOA FORMATS IN ONE FILE. ABORT.");
  }
  std::string out = any_tempo2 ? "FORMAT 1\n" : "";
  for (const Toa& toa : toas) {
    PRIWO_ASSIGN_OR_RETURN(const std::string line,
                           FormatLine(toa, format.value_or(toa.format)));
    out += line;
    out += '\n';
  }
  return out;
}

StatusOr<std::vector<Toa>> ReadToas(const std::filesystem::path& path,
                                    std::optional<ToaFormat> format) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseToas(text, format);
}

Status WriteToas(const std::filesystem::path& path,
                 const std::vector<Toa>& toas,
                 std::optional<ToaFormat> format) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatToas(toas, format));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::timing
