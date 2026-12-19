// Copyright 2026 The priwo Authors

#include "priwo/spotlight/header.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/base/text.hpp"
#include "priwo/gmrt/header.hpp"

namespace priwo::spotlight {
namespace {

enum class Kind {
  kString,
  kInt,
  kDouble,
  kNullableInt,
  kNullableDouble,
  kStringList,
  kMask
};

struct Spec {
  std::string_view label;
  std::string_view name;
  Kind kind;
};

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
    {"Channel width (Hz)", "df", Kind::kDouble},
    {"Frequency Ch. 0  (Hz)", "f0", Kind::kDouble},
    {"Sampling time  (uSec)", "dt", Kind::kDouble},
    {"Antennas pol1", "antX", Kind::kStringList},
    {"Antennas pol2", "antY", Kind::kStringList},
    {"Antenna mask pol1", "maskX", Kind::kMask},
    {"Antenna mask pol2", "maskY", Kind::kMask},
    {"Beam mode", "beammode", Kind::kString},
    {"No. of stokes", "npol", Kind::kInt},
    {"Num bits/sample", "nbits", Kind::kInt},
    {"De-Disperion DM", "dm", Kind::kNullableDouble},
    {"Total No. of Beams", "nbeams", Kind::kNullableInt},
    {"No. of PC Baselines", "nbaselines", Kind::kNullableInt},
    {"Total No. of Beams/host", "nbeamsperhost", Kind::kNullableInt},
    {"Date", "istdate", Kind::kString},
    {"IST Time", "isttime", Kind::kString},
});

StatusOr<RecordValue> Convert(const Spec& spec, std::string_view value) {
  const bool missing = value == "NA";
  switch (spec.kind) {
    case Kind::kString:
      return RecordValue(std::string(value));
    case Kind::kNullableInt:
      if (missing) return RecordValue(std::monostate());
      [[fallthrough]];
    case Kind::kInt: {
      PRIWO_ASSIGN_OR_RETURN(const std::int64_t number,
                             ParseInt(value, spec.label));
      return RecordValue(number);
    }
    case Kind::kNullableDouble:
      if (missing) return RecordValue(std::monostate());
      [[fallthrough]];
    case Kind::kDouble: {
      PRIWO_ASSIGN_OR_RETURN(const double number,
                             ParseDouble(value, spec.label));
      return RecordValue(number);
    }
    case Kind::kStringList: {
      std::vector<std::string> items;
      for (std::string_view item : SplitWhitespace(value)) {
        items.emplace_back(item);
      }
      return RecordValue(std::move(items));
    }
    case Kind::kMask: {
      PRIWO_ASSIGN_OR_RETURN(std::vector<bool> mask,
                             gmrt::internal::ParseMask(value));
      return RecordValue(std::move(mask));
    }
  }
  return InvalidArgumentError("UNKNOWN FIELD KIND. ABORT.");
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
    for (const Spec& spec : kSpecs) {
      if (spec.label != label) continue;
      PRIWO_ASSIGN_OR_RETURN(RecordValue value,
                             Convert(spec, Trim(line.substr(equals + 1))));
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
  PRIWO_RETURN_IF_ERROR(gmrt::internal::AddBand(header));

  // The beam coordinates follow two extra lines; as before, the last line
  // wins.
  NumberMap coords;
  for (std::size_t i = 2; i < extras.size(); ++i) {
    const std::vector<std::string_view> fields = SplitWhitespace(extras[i]);
    if (fields.size() != 4) {
      return InvalidArgumentError("INVALID BEAM COORDINATES \"" +
                                  std::string(extras[i]) + "\". ABORT.");
    }
    coords.clear();
    for (std::size_t j = 0; j < 4; ++j) {
      constexpr std::array<std::string_view, 4> kNames = {"ra", "dec", "bmidx",
                                                          "bmsubidx"};
      PRIWO_ASSIGN_OR_RETURN(const double value,
                             ParseDouble(fields[j], kNames[j]));
      coords.emplace_back(std::string(kNames[j]), value);
    }
  }
  header.Set("coords", std::move(coords));
  PRIWO_RETURN_IF_ERROR(gmrt::internal::AddDateTime(header));
  return header;
}

StatusOr<Record> ReadHeader(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseHeader(text);
}

Status WriteHeader(const std::filesystem::path& /*path*/,
                   const Record& /*header*/) {
  return UnimplementedError(
      "WRITING SPOTLIGHT HEADERS IS NOT SUPPORTED. ABORT.");
}

Status ReadRaw(const std::filesystem::path& /*path*/) {
  return UnimplementedError(
      "READING SPOTLIGHT RAW DATA IS NOT SUPPORTED. ABORT.");
}

Status WriteRaw(const std::filesystem::path& /*path*/, const Record& /*header*/,
                const ArrayView& /*data*/) {
  return UnimplementedError(
      "WRITING SPOTLIGHT RAW DATA IS NOT SUPPORTED. ABORT.");
}

}  // namespace priwo::spotlight
