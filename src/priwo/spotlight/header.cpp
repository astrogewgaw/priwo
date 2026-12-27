// Copyright 2026 The priwo Authors

#include "priwo/spotlight/header.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/base/text.hpp"
#include "priwo/gmrt/fields.hpp"
#include "priwo/gmrt/header.hpp"

namespace priwo::spotlight {
namespace {

using gmrt::internal::Convert;
using gmrt::internal::FormatLine;
using gmrt::internal::kHzPerMhz;
using gmrt::internal::Kind;
using gmrt::internal::RequireKeys;
using gmrt::internal::Spec;
using gmrt::internal::TrimValue;
using gmrt::internal::WrongType;

constexpr double kMaxBeamIndex = 1e9;  // Fits in an int.

constexpr std::array<std::string_view, 4> kBeamNames = {"ra", "dec", "bmidx",
                                                        "bmsubidx"};

// In the order in which they are written.
constexpr auto kSpecs = std::to_array<Spec>({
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
    {"Frequency Ch. 0  (Hz)", "f0", Kind::kDouble},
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
    {"No. of PC Baselines", "nbaselines", Kind::kNullableInt},
    {"Total No. of Beams", "nbeams", Kind::kNullableInt},
    {"Total No. of Beams/host", "nbeamsperhost", Kind::kNullableInt},
    {"Date", "istdate", Kind::kString},
    {"IST Time", "isttime", Kind::kString},
});

StatusOr<std::string> FormatBeam(const NumberMap& beam) {
  std::array<double, kBeamNames.size()> values{};
  for (std::size_t i = 0; i < kBeamNames.size(); ++i) {
    const auto found = std::ranges::find_if(
        beam, [&](const auto& entry) { return entry.first == kBeamNames[i]; });
    if (found == beam.end()) {
      return InvalidArgumentError(
          "MISSING KEY \"" + std::string(kBeamNames[i]) + "\" IN BEAM. ABORT.");
    }
    values[i] = found->second;
    const bool is_index = i >= 2;
    if (!std::isfinite(values[i]) ||
        (is_index && (values[i] != std::trunc(values[i]) ||
                      std::fabs(values[i]) > kMaxBeamIndex))) {
      return InvalidArgumentError("INVALID \"" + std::string(kBeamNames[i]) +
                                  "\" IN BEAM. ABORT.");
    }
  }
  std::string line =
      StrFormat("%15.10f %15.10f      %3d         %3d\n", values[0], values[1],
                static_cast<int>(values[2]), static_cast<int>(values[3]));
  // Only the leading space tells a beam from a "key = value" line.
  if (!line.starts_with(' ')) {
    return InvalidArgumentError("\"ra\" OF BEAM OUT OF RANGE. ABORT.");
  }
  return line;
}

StatusOr<std::string> FormatBeams(const Record& header) {
  std::vector<NumberMap> beams;
  if (header.Find("beams") != nullptr) {
    const auto* all = header.Get<std::vector<NumberMap>>("beams");
    if (all == nullptr) return WrongType("beams");
    beams = *all;
  } else if (header.Find("coords") != nullptr) {
    const auto* last = header.Get<NumberMap>("coords");
    if (last == nullptr) return WrongType("coords");
    if (!last->empty()) beams.push_back(*last);
  }
  std::string out;
  for (const NumberMap& beam : beams) {
    PRIWO_ASSIGN_OR_RETURN(const std::string line, FormatBeam(beam));
    out += line;
  }
  return out;
}

}  // namespace

StatusOr<Record> ParseHeader(std::string_view text) {
  Record header;
  std::vector<std::string_view> extras;
  for (std::string_view line : SplitLines(text)) {
    if (line.starts_with('#') || line.starts_with(' ')) {
      extras.push_back(line);
      continue;
    }
    if (Trim(line).empty()) continue;
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos ||
        line.find('=', equals + 1) != std::string_view::npos) {
      return InvalidArgumentError("INVALID LINE \"" + std::string(line) +
                                  "\" IN SPOTLIGHT HEADER. ABORT.");
    }
    const std::string_view label = Trim(line.substr(0, equals));
    const std::string_view value_text = line.substr(equals + 1);
    for (const Spec& spec : kSpecs) {
      if (spec.label != label) continue;
      PRIWO_ASSIGN_OR_RETURN(RecordValue value,
                             Convert(spec, TrimValue(spec, value_text)));
      header.Set(spec.name, std::move(value));
    }
  }
  if (header.fields().empty()) {
    return InvalidArgumentError("FAILED TO READ HEADER. ABORT.");
  }
  for (std::string_view name : {"f0", "df", "nf", "dt", "nbits"}) {
    if (header.Find(name) == nullptr) {
      return InvalidArgumentError(std::string(name) +
                                  " NOT IN METADATA. ABORT.");
    }
  }
  if (header.Get<std::string>("istdate") == nullptr) {
    return InvalidArgumentError("DATE FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  if (header.Get<std::string>("isttime") == nullptr) {
    return InvalidArgumentError(
        "IST TIME FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  if (header.Get<std::int64_t>("nbeams") == nullptr) {
    return InvalidArgumentError("NBEAMS FIELD MISSING. FILE CORRUPTED. ABORT.");
  }
  for (std::string_view name : {"f0", "df"}) {
    const auto* value = header.Get<double>(name);
    if (value == nullptr) return WrongType(name);
    header.Set(name, *value / kHzPerMhz);
  }
  // AddBand derives bw, but the file's own value need not be the same.
  std::optional<double> bandwidth;
  if (const auto* bw = header.Get<double>("bw")) bandwidth = *bw;
  PRIWO_RETURN_IF_ERROR(gmrt::internal::AddBand(header));
  if (bandwidth.has_value()) header.Set("bw", *bandwidth);

  // The beam coordinates follow two extra lines.
  std::vector<NumberMap> beams;
  for (std::size_t i = 2; i < extras.size(); ++i) {
    const std::vector<std::string_view> fields = SplitWhitespace(extras[i]);
    if (fields.size() != 4) {
      return InvalidArgumentError("INVALID BEAM COORDINATES \"" +
                                  std::string(extras[i]) + "\". ABORT.");
    }
    NumberMap beam;
    for (std::size_t j = 0; j < kBeamNames.size(); ++j) {
      PRIWO_ASSIGN_OR_RETURN(const double value,
                             ParseDouble(fields[j], kBeamNames[j]));
      beam.emplace_back(std::string(kBeamNames[j]), value);
    }
    beams.push_back(std::move(beam));
  }
  header.Set("coords", beams.empty() ? NumberMap() : beams.back());
  header.Set("beams", std::move(beams));
  PRIWO_RETURN_IF_ERROR(gmrt::internal::AddDateTime(header));
  return header;
}

StatusOr<Record> ReadHeader(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseHeader(text);
}

bool IsWritten(std::string_view key) {
  return key == "fl" || key == "fh" || key == "beams" || key == "coords" ||
         std::ranges::any_of(
             kSpecs, [&](const Spec& spec) { return spec.name == key; });
}

StatusOr<std::string> FormatHeader(const Record& header) {
  PRIWO_RETURN_IF_ERROR(RequireKeys(header, {"f0", "df", "nf", "dt", "nbits",
                                             "nbeams", "istdate", "isttime"}));
  if (header.Get<std::monostate>("nbeams") != nullptr) {
    return WrongType("nbeams");
  }
  std::string out;
  for (const Spec& spec : kSpecs) {
    if (spec.name == "nbaselines") {
      out += "## -------------------------------------------------------\n";
    } else if (spec.name == "istdate") {
      out += "## -         RA             DEC   BM-Idx   BM-SubIdx\n";
      PRIWO_ASSIGN_OR_RETURN(const std::string beams, FormatBeams(header));
      out += beams;
    }
    if (header.Find(spec.name) == nullptr) continue;
    PRIWO_ASSIGN_OR_RETURN(const std::string line,
                           FormatLine(header, spec, /*dt_to_usec=*/1.0));
    out += line;
  }
  return out;
}

Status WriteHeader(const std::filesystem::path& path, const Record& header) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatHeader(header));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::spotlight
