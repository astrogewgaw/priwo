// Copyright 2026 The priwo Authors

#include "priwo/gmrt/header.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/base/text.hpp"
#include "priwo/gmrt/fields.hpp"

namespace priwo::gmrt {
namespace {

using internal::Convert;
using internal::FormatLine;
using internal::Kind;
using internal::RequireKeys;
using internal::Spec;
using internal::TrimValue;

constexpr auto kHeaderSpecs = std::to_array<Spec>({
    {"Site", "site", Kind::kString},
    {"Observer", "observer", Kind::kString},
    {"Proposal", "proposal", Kind::kString},
    {"Array Mode", "beammode", Kind::kString},
    {"Observing Mode", "obsmode", Kind::kString},
    {"Date", "istdate", Kind::kString},
    {"Num Antennas", "nant", Kind::kInt},
    {"Antenna List", "antlist", Kind::kString},
    {"Num Channels", "nf", Kind::kInt},
    {"Channel width", "df", Kind::kDouble},
    {"Frequency Ch.1", "f0", Kind::kDouble},
    {"Num bits/sample", "nbits", Kind::kInt},
    {"MJD", "mjdi", Kind::kDouble},
    {"UTC", "isttime", Kind::kString},
    {"Source", "source", Kind::kString},
    {"Coordinates", "coords", Kind::kString},
    {"Obs. Length", "obslen", Kind::kInt},
    {"Bad Channels", "badchans", Kind::kString},
    {"Bit shift value", "bitshift", Kind::kInt},
    {"Sampling Time", "dt", Kind::kDouble},
    {"Polarizations", "npol", Kind::kPol},
    {"Drift Rate", "driftrates", Kind::kDoubleList},
});

// In the order in which they are written.
constexpr auto kAsciiSpecs = std::to_array<Spec>({
    {"Header file", "fname", Kind::kString},
    {"Beam ID", "beamid", Kind::kInt},
    {"Host ID", "hostid", Kind::kInt},
    {"Host name", "hostname", Kind::kString},
    {"GTAC code", "gtaccode", Kind::kString},
    {"Observer", "observer", Kind::kString},
    {"GTAC title", "gtactitle", Kind::kString},
    {"Source", "source", Kind::kString},
    {"Source RA (Rad)", "ra", Kind::kDouble},
    {"Source DEC (Rad)", "dec", Kind::kDouble},
    {"Channels", "nf", Kind::kInt},
    {"Bandwidth (MHz)", "bw", Kind::kDouble},
    {"Frequency Ch.1  (Hz)", "f0", Kind::kDouble},
    {"Channel width (Hz)", "df", Kind::kDouble},
    {"Sampling time  (uSec)", "dt", Kind::kDouble},
    {"Antenna mask pol1", "maskX", Kind::kMask},
    {"Antennas pol1", "antX", Kind::kStringList},
    {"Antenna mask pol2", "maskY", Kind::kMask},
    {"Antennas pol2", "antY", Kind::kStringList},
    {"Beam mode", "beammode", Kind::kString},
    {"No. of stokes", "npol", Kind::kInt},
    {"Num bits/sample", "nbits", Kind::kInt},
    {"De-Disperion DM", "dm", Kind::kNullableDouble},
    {"PFB", "pfb", Kind::kBool},
    {"PFB number of taps", "pfbtaps", Kind::kNullableDouble},
    {"WALSH", "walsh", Kind::kBool},
    {"Broad-band RFI Filter", "rfifilter", Kind::kBool},
    {"Date", "istdate", Kind::kString},
    {"IST Time", "isttime", Kind::kString},
});

const Spec* Lookup(std::span<const Spec> specs, std::string_view label) {
  for (const Spec& spec : specs) {
    if (spec.label == label) return &spec;
  }
  return nullptr;
}

// Finds the single " : " separator (a colon with whitespace on both sides).
std::size_t FindColonSeparator(std::string_view line) {
  std::size_t found = std::string_view::npos;
  for (std::size_t i = 1; i + 1 < line.size(); ++i) {
    if (line[i] == ':' &&
        std::isspace(static_cast<unsigned char>(line[i - 1])) != 0 &&
        std::isspace(static_cast<unsigned char>(line[i + 1])) != 0) {
      if (found != std::string_view::npos) return std::string_view::npos;
      found = i;
    }
  }
  // "key :", without a value.
  if (found == std::string_view::npos && line.size() > 1 &&
      line.back() == ':' &&
      std::isspace(static_cast<unsigned char>(line[line.size() - 2])) != 0) {
    return line.size() - 1;
  }
  return found;
}

Status RequireFields(const Record& header, std::string_view what) {
  if (header.fields().empty()) {
    return InvalidArgumentError("FAILED TO READ HEADER. ABORT.");
  }
  for (std::string_view name : {"f0", "df", "nf", "dt", "nbits"}) {
    if (header.Find(name) == nullptr) {
      return InvalidArgumentError(std::string(name) + " NOT IN " +
                                  std::string(what) + " METADATA. ABORT.");
    }
  }
  return OkStatus();
}

// Splits "hh:mm:ss.s" into its three parts.
StatusOr<std::vector<std::string_view>> SplitColons(std::string_view text) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (true) {
    const std::size_t colon = text.find(':', start);
    parts.push_back(Trim(text.substr(start, colon - start)));
    if (colon == std::string_view::npos) break;
    start = colon + 1;
  }
  if (parts.size() != 3) {
    return InvalidArgumentError("INVALID COORDINATES \"" + std::string(text) +
                                "\" IN GMRT HDR. ABORT.");
  }
  return parts;
}

}  // namespace

namespace internal {

Status AddBand(Record& header) {
  const auto* f0 = header.Get<double>("f0");
  const auto* df = header.Get<double>("df");
  const auto* nf = header.Get<std::int64_t>("nf");
  if (f0 == nullptr || df == nullptr || nf == nullptr) {
    return TypeMismatchError("WRONG TYPE FOR f0, df OR nf. ABORT.");
  }
  const double start = *f0;
  const double width = std::fabs(*df);
  const double bandwidth = static_cast<double>(*nf) * width;
  if (*df < 0) {
    header.Set("fh", start);
    header.Set("df", width);
    header.Set("bw", bandwidth);
    header.Set("fl", start - bandwidth + 0.5 * width);
  } else {
    header.Set("fl", start);
    header.Set("bw", bandwidth);
    header.Set("fh", start + bandwidth - 0.5 * width);
  }
  return OkStatus();
}

Status AddDateTime(Record& header) {
  const auto* date = header.Get<std::string>("istdate");
  const auto* time = header.Get<std::string>("isttime");
  if (date == nullptr) {
    return InvalidArgumentError("DATE FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  if (time == nullptr) {
    return InvalidArgumentError(
        "IST TIME FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  // Drop the last three digits of the seconds, if they have more than three.
  const std::size_t dot = time->find('.');
  const bool drop = dot != std::string::npos && time->size() - dot > 4;
  const std::string clock = time->substr(0, time->size() - (drop ? 3 : 0));
  header.Set("istdatetime", *date + " " + clock);
  return OkStatus();
}

}  // namespace internal

StatusOr<Record> ParseHeader(std::string_view text) {
  Record header;
  for (std::string_view line : SplitLines(text)) {
    if (line.starts_with('#') || Trim(line).empty()) continue;
    const std::size_t colon = FindColonSeparator(line);
    if (colon == std::string_view::npos) {
      return InvalidArgumentError("INVALID LINE \"" + std::string(line) +
                                  "\" IN GMRT HDR. ABORT.");
    }
    const Spec* spec = Lookup(kHeaderSpecs, Trim(line.substr(0, colon)));
    if (spec == nullptr) continue;  // Unknown keys are ignored.
    PRIWO_ASSIGN_OR_RETURN(RecordValue value,
                           Convert(*spec, Trim(line.substr(colon + 1))));
    header.Set(spec->name, std::move(value));
  }
  PRIWO_RETURN_IF_ERROR(RequireFields(header, "GMRT HDR"));

  const auto* coords = header.Get<std::string>("coords");
  if (coords == nullptr) {
    return InvalidArgumentError("COORDINATES MISSING IN GMRT HDR. ABORT.");
  }
  const std::size_t comma = coords->find(',');
  if (comma == std::string::npos ||
      coords->find(',', comma + 1) != std::string::npos) {
    return InvalidArgumentError("INVALID COORDINATES IN GMRT HDR. ABORT.");
  }
  const std::string coord_text = *coords;
  PRIWO_ASSIGN_OR_RETURN(
      const std::vector<std::string_view> ra,
      SplitColons(Trim(std::string_view(coord_text).substr(0, comma))));
  PRIWO_ASSIGN_OR_RETURN(
      const std::vector<std::string_view> dec,
      SplitColons(Trim(std::string_view(coord_text).substr(comma + 1))));
  const std::string ra_text = std::string(ra[0]) + "h" + std::string(ra[1]) +
                              "m" + std::string(ra[2]) + "s";
  const std::string dec_text = std::string(dec[0]) + "d" + std::string(dec[1]) +
                               "m" + std::string(dec[2]) + "s";
  header.Set("ra", ra_text);
  header.Set("dec", dec_text);
  header.Set("coords", ra_text + " " + dec_text);

  const auto* dt = header.Get<double>("dt");
  if (dt == nullptr) return TypeMismatchError("WRONG TYPE FOR dt. ABORT.");
  header.Set("dt", *dt * 1e6);
  PRIWO_RETURN_IF_ERROR(internal::AddBand(header));
  PRIWO_RETURN_IF_ERROR(internal::AddDateTime(header));
  return header;
}

StatusOr<Record> ParseAsciiHeader(std::string_view text) {
  Record header;
  for (std::string_view line : SplitLines(text)) {
    if (line.starts_with('#') || line.starts_with(' ') || Trim(line).empty()) {
      continue;
    }
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos ||
        line.find('=', equals + 1) != std::string_view::npos) {
      return InvalidArgumentError("INVALID LINE \"" + std::string(line) +
                                  "\" IN GMRT AHDR. ABORT.");
    }
    const Spec* spec = Lookup(kAsciiSpecs, Trim(line.substr(0, equals)));
    if (spec == nullptr) continue;
    PRIWO_ASSIGN_OR_RETURN(
        RecordValue value,
        Convert(*spec, TrimValue(*spec, line.substr(equals + 1))));
    header.Set(spec->name, std::move(value));
  }
  PRIWO_RETURN_IF_ERROR(RequireFields(header, "GMRT AHDR"));
  if (header.Get<std::string>("istdate") == nullptr) {
    return InvalidArgumentError("DATE FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  if (header.Get<std::string>("isttime") == nullptr) {
    return InvalidArgumentError(
        "IST TIME FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  // Hz and microseconds to MHz and seconds.
  for (std::string_view key : {"f0", "df", "dt"}) {
    const auto* value = header.Get<double>(key);
    if (value == nullptr) {
      return TypeMismatchError("WRONG TYPE FOR " + std::string(key) +
                               ". ABORT.");
    }
    header.Set(key, *value * 1e-6);
  }
  // AddBand derives bw, but the file's own value need not be the same.
  std::optional<double> bandwidth;
  if (const auto* bw = header.Get<double>("bw")) bandwidth = *bw;
  PRIWO_RETURN_IF_ERROR(internal::AddBand(header));
  if (bandwidth.has_value()) header.Set("bw", *bandwidth);
  PRIWO_RETURN_IF_ERROR(internal::AddDateTime(header));
  return header;
}

StatusOr<Record> ReadHeader(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseHeader(text);
}

StatusOr<Record> ReadAsciiHeader(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseAsciiHeader(text);
}

bool IsAsciiKeyWritten(std::string_view key) {
  return key == "fl" || key == "fh" ||
         std::ranges::any_of(
             kAsciiSpecs, [&](const Spec& spec) { return spec.name == key; });
}

StatusOr<std::string> FormatAsciiHeader(const Record& header) {
  PRIWO_RETURN_IF_ERROR(RequireKeys(
      header, {"f0", "df", "nf", "dt", "nbits", "istdate", "isttime"}));
  std::string out;
  for (const Spec& spec : kAsciiSpecs) {
    if (header.Find(spec.name) == nullptr) continue;
    PRIWO_ASSIGN_OR_RETURN(const std::string line,
                           FormatLine(header, spec, /*dt_to_usec=*/1e6));
    out += line;
  }
  return out;
}

Status WriteAsciiHeader(const std::filesystem::path& path,
                        const Record& header) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatAsciiHeader(header));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::gmrt
