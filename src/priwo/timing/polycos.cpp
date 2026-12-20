// Copyright 2026 The priwo Authors

#include "priwo/timing/polycos.hpp"

#include <cctype>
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
constexpr double kDopplerUnit = 1e-4;

Status Invalid(std::string_view line, std::string_view why) {
  return InvalidArgumentError("INVALID POLYCO LINE \"" + std::string(line) +
                              "\": " + std::string(why) + ". ABORT.");
}

std::string Right(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(width - text.size(), ' ') + std::string(text);
}

std::string Left(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(text) + std::string(width - text.size(), ' ');
}

// C's "%.16E".
std::string Coefficient(double value) {
  return Right(StrFormat("%.16E", value), 25);
}

// Parses one block from `lines`, starting at `start`. Returns the number of
// lines used.
StatusOr<std::size_t> ParseBlock(const std::vector<std::string_view>& lines,
                                 std::size_t start, Polyco& block) {
  const std::string_view first = lines[start];
  std::vector<std::string_view> t1 = SplitWhitespace(first);
  if (t1.size() == 6) {
    // Doppler and log10(rms) can run together: "0.605-10.064".
    const std::string_view last = t1.back();
    const std::size_t minus = last.rfind('-');
    if (minus != std::string_view::npos && minus > 0) {
      t1.back() = last.substr(0, minus);
      t1.push_back(last.substr(minus));
    }
  }
  if (t1.size() < 5) return Invalid(first, "needs at least 5 fields");
  if (start + 1 >= lines.size()) {
    return DataLossError("UNEXPECTED END OF POLYCOS FILE. ABORT.");
  }
  const std::string_view second = lines[start + 1];
  const std::vector<std::string_view> t2 = SplitWhitespace(second);
  if (t2.size() < 6) return Invalid(second, "needs at least 6 fields");
  PRIWO_ASSIGN_OR_RETURN(const std::int64_t ncoeff, ParseInt(t2[4], "NCOEFF"));
  if (ncoeff < 0) return Invalid(second, "negative NCOEFF");
  const std::size_t nlines =
      (static_cast<std::size_t>(ncoeff) + kCoeffsPerLine - 1) / kCoeffsPerLine;
  if (start + 2 + nlines > lines.size()) {
    return DataLossError("UNEXPECTED END OF POLYCOS FILE. ABORT.");
  }
  for (std::size_t i = 0; i < nlines; ++i) {
    for (std::string_view field : SplitWhitespace(lines[start + 2 + i])) {
      PRIWO_ASSIGN_OR_RETURN(const double coeff,
                             ParseDouble(field, "coefficient"));
      block.coeffs.push_back(coeff);
    }
  }
  if (block.coeffs.size() != static_cast<std::size_t>(ncoeff)) {
    return InvalidArgumentError(
        "WRONG NUMBER OF COEFFICIENTS IN POLYCOS FILE. ABORT.");
  }
  block.psr = std::string(t1[0]);
  block.date = std::string(t1[1]);
  block.utc = std::string(t1[2]);
  PRIWO_ASSIGN_OR_RETURN(block.tmid, ParseMjd(t1[3], "TMID"));
  PRIWO_ASSIGN_OR_RETURN(block.dm, ParseDouble(t1[4], "DM"));
  if (t1.size() > 5) {
    PRIWO_ASSIGN_OR_RETURN(const double doppler, ParseDouble(t1[5], "doppler"));
    block.doppler = doppler * kDopplerUnit;
  }
  if (t1.size() > 6) {
    PRIWO_ASSIGN_OR_RETURN(block.log10rms, ParseDouble(t1[6], "log10rms"));
  }
  PRIWO_ASSIGN_OR_RETURN(block.refphz, ParseMjd(t2[0], "RPHASE"));
  PRIWO_ASSIGN_OR_RETURN(block.f0, ParseDouble(t2[1], "F0"));
  block.obs = std::string(t2[2]);
  PRIWO_ASSIGN_OR_RETURN(block.dataspan, ParseInt(t2[3], "data span"));
  if (block.dataspan < 0) return Invalid(second, "negative data span");
  PRIWO_ASSIGN_OR_RETURN(block.obsfreq,
                         ParseDouble(t2[5], "observing frequency"));
  if (t2.size() > 6) {
    PRIWO_ASSIGN_OR_RETURN(block.binphz, ParseDouble(t2[6], "binary phase"));
  }
  if (t2.size() > 7) {
    PRIWO_ASSIGN_OR_RETURN(block.binfreq,
                           ParseDouble(t2[7], "binary frequency"));
  }
  const std::size_t used = 2 + nlines;
  for (std::size_t i = 0; i < used; ++i) {
    block.raw.emplace_back(lines[start + i]);
  }
  return used;
}

// The shortest text that reads back as `value`, like Rust's Display.
std::string Shortest(double value) {
  std::string text = FormatShortest(value);
  if (text.find_first_of(".eEn") == std::string::npos) text += "";
  return text;
}

StatusOr<std::vector<std::string>> FormatBlock(const Polyco& block) {
  if (!block.raw.empty()) {
    std::vector<std::string_view> views(block.raw.begin(), block.raw.end());
    Polyco original;
    const StatusOr<std::size_t> used = ParseBlock(views, 0, original);
    if (used.ok() && *used == views.size() && original.SameValues(block)) {
      return block.raw;
    }
  }
  if (block.coeffs.empty()) {
    return InvalidArgumentError("A POLYCO BLOCK NEEDS COEFFICIENTS. ABORT.");
  }
  if (!(block.tmid.frac >= 0.0 && block.tmid.frac < 1.0) ||
      !(block.refphz.frac >= 0.0 && block.refphz.frac < 1.0)) {
    return InvalidArgumentError("POLYCO FRACTIONS MUST BE IN [0, 1). ABORT.");
  }
  for (const std::string* text :
       {&block.psr, &block.date, &block.utc, &block.obs}) {
    if (text->empty() || text->find_first_of(" \t\r\n") != std::string::npos) {
      return InvalidArgumentError(
          "POLYCO TEXT FIELDS MUST BE NON-EMPTY WITHOUT SPACES. ABORT.");
    }
  }
  std::string first =
      Left(block.psr, 10) + Right(block.date, 10) + Right(block.utc, 11) +
      Right(FormatMjd(block.tmid, 11), 20) + StrFormat("%21.6f", block.dm);
  if (block.doppler) {
    first += StrFormat("%7.3f", *block.doppler / kDopplerUnit);
    if (block.log10rms) first += StrFormat("%7.3f", *block.log10rms);
  }
  std::string second = Right(FormatMjd(block.refphz, 6), 20) +
                       StrFormat("%18.12f", block.f0) + Right(block.obs, 5) +
                       StrFormat("%5" PRId64 "%5zu%15.3f", block.dataspan,
                                 block.coeffs.size(), block.obsfreq);
  if (block.binphz) {
    second += Right(Shortest(*block.binphz), 10);
    if (block.binfreq) second += " " + Shortest(*block.binfreq);
  }
  std::vector<std::string> out = {first, Left(second, 79)};
  for (std::size_t i = 0; i < block.coeffs.size(); i += kCoeffsPerLine) {
    std::string row;
    for (std::size_t j = i; j < block.coeffs.size() && j < i + kCoeffsPerLine;
         ++j) {
      row += Coefficient(block.coeffs[j]);
    }
    out.push_back(row);
  }
  return out;
}

}  // namespace

bool Polyco::SameValues(const Polyco& other) const {
  return psr == other.psr && date == other.date && utc == other.utc &&
         tmid.day == other.tmid.day && tmid.frac == other.tmid.frac &&
         dm == other.dm && doppler == other.doppler &&
         log10rms == other.log10rms && refphz.day == other.refphz.day &&
         refphz.frac == other.refphz.frac && f0 == other.f0 &&
         obs == other.obs && dataspan == other.dataspan &&
         obsfreq == other.obsfreq && binphz == other.binphz &&
         binfreq == other.binfreq && coeffs == other.coeffs;
}

StatusOr<PolycoFile> ParsePolycos(std::string_view text) {
  PolycoFile file;
  file.crlf = text.find("\r\n") != std::string_view::npos;
  file.final_newline = text.empty() || text.back() == '\n';
  const std::vector<std::string_view> lines = SplitLines(text);
  std::size_t i = 0;
  while (i < lines.size()) {
    if (Trim(lines[i]).empty()) {
      ++i;
      continue;
    }
    Polyco block;
    PRIWO_ASSIGN_OR_RETURN(const std::size_t used, ParseBlock(lines, i, block));
    file.blocks.push_back(std::move(block));
    i += used;
  }
  return file;
}

StatusOr<std::string> FormatPolycos(const PolycoFile& file) {
  const std::string eol = file.crlf ? "\r\n" : "\n";
  std::vector<std::string> lines;
  for (const Polyco& block : file.blocks) {
    PRIWO_ASSIGN_OR_RETURN(std::vector<std::string> block_lines,
                           FormatBlock(block));
    for (std::string& line : block_lines) lines.push_back(std::move(line));
  }
  std::string out;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    out += lines[i];
    if (i + 1 < lines.size() || file.final_newline) out += eol;
  }
  return out;
}

StatusOr<PolycoFile> ReadPolycos(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParsePolycos(text);
}

Status WritePolycos(const std::filesystem::path& path, const PolycoFile& file) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatPolycos(file));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::timing
