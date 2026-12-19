// Copyright 2026 The priwo Authors

#include "priwo/timing/polycos.hpp"

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"

namespace priwo::timing {
namespace {

constexpr std::size_t kCoeffsPerLine = 3;

// Centres `text` in `width` columns, with any odd space on the right, like
// Python's "{:^N}".
std::string Center(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  const std::size_t pad = width - text.size();
  const std::size_t left = pad / 2;
  return std::string(left, ' ') + std::string(text) +
         std::string(pad - left, ' ');
}

std::string Right(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(width - text.size(), ' ') + std::string(text);
}

std::string Left(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(text) + std::string(width - text.size(), ' ');
}

Status Invalid(std::string_view line) {
  return InvalidArgumentError("INVALID LINE IN POLYCOS FILE: \"" +
                              std::string(line) + "\". ABORT.");
}

// Parses the first header line: psr date utc tmid dm [doppler [log10rms]].
// TEMPO may run doppler and log10rms together ("0.605-6.064").
Status ParseFirstLine(std::string_view line, Polyco& polyco) {
  const std::vector<std::string_view> fields = SplitWhitespace(line);
  if (fields.size() < 5 || fields.size() > 7) return Invalid(line);
  polyco.psr = std::string(fields[0]);
  polyco.date = std::string(fields[1]);
  polyco.utc = std::string(fields[2]);
  PRIWO_ASSIGN_OR_RETURN(polyco.tmid, ParseMjd(fields[3], "TMID"));
  PRIWO_ASSIGN_OR_RETURN(polyco.dm, ParseDouble(fields[4], "DM"));
  std::string_view doppler;
  std::string_view log10rms;
  // TEMPO's layout puts doppler in columns 73-79 and log10rms in 80-86, so
  // either may be blank, or the two may run together ("0.605-6.064").
  constexpr std::size_t kDopplerColumn = 72;
  constexpr std::size_t kLog10RmsColumn = 79;
  const std::string_view head = line.substr(0, kDopplerColumn);
  if (line.size() > kDopplerColumn && SplitWhitespace(head).size() == 5) {
    doppler =
        Trim(line.substr(kDopplerColumn, kLog10RmsColumn - kDopplerColumn));
    if (line.size() > kLog10RmsColumn) {
      log10rms = Trim(line.substr(kLog10RmsColumn));
    }
  } else if (fields.size() == 7) {
    doppler = fields[5];
    log10rms = fields[6];
  } else if (fields.size() == 6) {
    const std::size_t minus = fields[5].rfind('-');
    if (minus != std::string_view::npos && minus > 0 &&
        fields[5][minus - 1] != 'E' && fields[5][minus - 1] != 'e') {
      doppler = fields[5].substr(0, minus);
      log10rms = fields[5].substr(minus);
    } else {
      doppler = fields[5];
    }
  }
  if (!doppler.empty()) {
    PRIWO_ASSIGN_OR_RETURN(polyco.doppler, ParseDouble(doppler, "doppler"));
  }
  if (!log10rms.empty()) {
    PRIWO_ASSIGN_OR_RETURN(polyco.log10rms, ParseDouble(log10rms, "log10rms"));
  }
  return OkStatus();
}

// Parses: refphz f0 obs dataspan ncoeff obsfreq [binphz].
Status ParseSecondLine(std::string_view line, Polyco& polyco) {
  const std::vector<std::string_view> fields = SplitWhitespace(line);
  if (fields.size() < 6 || fields.size() > 7) return Invalid(line);
  PRIWO_ASSIGN_OR_RETURN(polyco.refphz, ParseDouble(fields[0], "RPHASE"));
  PRIWO_ASSIGN_OR_RETURN(polyco.f0, ParseDouble(fields[1], "F0"));
  polyco.obs = std::string(fields[2]);
  PRIWO_ASSIGN_OR_RETURN(polyco.dataspan, ParseInt(fields[3], "data span"));
  PRIWO_ASSIGN_OR_RETURN(polyco.ncoeff, ParseInt(fields[4], "NCOEFF"));
  PRIWO_ASSIGN_OR_RETURN(polyco.obsfreq,
                         ParseDouble(fields[5], "observing frequency"));
  if (fields.size() == 7) {
    PRIWO_ASSIGN_OR_RETURN(polyco.binphz,
                           ParseDouble(fields[6], "binary phase"));
  }
  if (polyco.ncoeff < 1) {
    return InvalidArgumentError("INVALID NCOEFF IN POLYCOS FILE. ABORT.");
  }
  return OkStatus();
}

std::string Optional(const std::optional<double>& value, const char* format,
                     std::size_t width) {
  if (!value.has_value()) return std::string(width, ' ');
  return StrFormat(format, *value);
}

}  // namespace

StatusOr<std::vector<Polyco>> ParsePolycos(std::string_view text) {
  std::vector<std::string_view> lines;
  for (std::string_view line : SplitLines(text)) {
    if (!Trim(line).empty()) lines.push_back(line);
  }
  std::vector<Polyco> polycos;
  std::size_t i = 0;
  while (i < lines.size()) {
    if (i + 2 > lines.size()) {
      return DataLossError("UNEXPECTED END OF POLYCOS FILE. ABORT.");
    }
    Polyco polyco;
    PRIWO_RETURN_IF_ERROR(ParseFirstLine(lines[i++], polyco));
    PRIWO_RETURN_IF_ERROR(ParseSecondLine(lines[i++], polyco));
    const auto ncoeff = static_cast<std::size_t>(polyco.ncoeff);
    while (polyco.coeffs.size() < ncoeff) {
      if (i >= lines.size()) {
        return DataLossError("UNEXPECTED END OF POLYCOS FILE. ABORT.");
      }
      for (std::string_view field : SplitWhitespace(lines[i])) {
        PRIWO_ASSIGN_OR_RETURN(const double coeff,
                               ParseDouble(field, "coefficient"));
        polyco.coeffs.push_back(coeff);
      }
      ++i;
    }
    if (polyco.coeffs.size() != ncoeff) {
      return InvalidArgumentError(
          "WRONG NUMBER OF COEFFICIENTS IN POLYCOS FILE. ABORT.");
    }
    polycos.push_back(std::move(polyco));
  }
  return polycos;
}

StatusOr<std::string> FormatPolycos(const std::vector<Polyco>& polycos) {
  std::string out;
  for (const Polyco& polyco : polycos) {
    if (std::cmp_not_equal(polyco.ncoeff, polyco.coeffs.size())) {
      return InvalidArgumentError(
          "NCOEFF (= " + std::to_string(polyco.ncoeff) + ") DOES NOT MATCH " +
          std::to_string(polyco.coeffs.size()) + " COEFFICIENTS. ABORT.");
    }
    if (!(polyco.tmid.frac >= 0.0 && polyco.tmid.frac < 1.0)) {
      return InvalidArgumentError("TMIDF MUST BE IN [0, 1). ABORT.");
    }
    for (const std::string* text :
         {&polyco.psr, &polyco.date, &polyco.utc, &polyco.obs}) {
      if (text->find_first_of(" \t\n") != std::string::npos || text->empty()) {
        return InvalidArgumentError(
            "POLYCO TEXT FIELDS MUST BE NON-EMPTY WITHOUT SPACES. ABORT.");
      }
    }
    out += Left(polyco.psr, 10);
    out += Right(polyco.date, 10);
    out += Right(polyco.utc, 11);
    out += Right(FormatMjd(polyco.tmid, 11), 20);
    out += StrFormat("%21.6f", polyco.dm);
    out += Optional(polyco.doppler, "%7.3f", 7);
    out += Optional(polyco.log10rms, "%7.3f", 7);
    out += '\n';
    out += StrFormat("%20.6f", polyco.refphz);
    out += Center(StrFormat("%.12f", polyco.f0), 20);
    out += Center(polyco.obs, 5);
    out += Center(StrFormat("%" PRId64, polyco.dataspan), 5);
    out += Center(StrFormat("%" PRId64, polyco.ncoeff), 4);
    out += Center(StrFormat("%.3f", polyco.obsfreq), 21);
    if (const std::optional<double>& binphz = polyco.binphz) {
      out += Center(StrFormat("%.0f", binphz.value()), 4);
    } else {
      out += std::string(4, ' ');
    }
    out += '\n';
    for (std::size_t i = 0; i < polyco.coeffs.size(); ++i) {
      out += StrFormat("%25.16E", polyco.coeffs[i]);
      if (i % kCoeffsPerLine == kCoeffsPerLine - 1 ||
          i + 1 == polyco.coeffs.size()) {
        out += '\n';
      }
    }
  }
  return out;
}

StatusOr<std::vector<Polyco>> ReadPolycos(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParsePolycos(text);
}

Status WritePolycos(const std::filesystem::path& path,
                    const std::vector<Polyco>& polycos) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatPolycos(polycos));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::timing
