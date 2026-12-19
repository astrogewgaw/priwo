// Copyright 2026 The priwo Authors

#include "priwo/gmrt/header.hpp"

#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/base/text.hpp"

namespace priwo::gmrt {
namespace {

enum class Kind {
  kString,
  kInt,
  kDouble,
  kPol,
  kDoubleList,
  kBool,
  kNullableDouble,
  kStringList,
  kMask
};

struct Spec {
  std::string_view label;
  std::string_view name;
  Kind kind;
};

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

StatusOr<RecordValue> Convert(const Spec& spec, std::string_view value) {
  switch (spec.kind) {
    case Kind::kString:
      return RecordValue(std::string(value));
    case Kind::kInt: {
      PRIWO_ASSIGN_OR_RETURN(const std::int64_t number,
                             ParseInt(value, spec.label));
      return RecordValue(number);
    }
    case Kind::kDouble: {
      PRIWO_ASSIGN_OR_RETURN(const double number,
                             ParseDouble(value, spec.label));
      return RecordValue(number);
    }
    case Kind::kPol:
      return RecordValue(std::int64_t{value == "Total I" ? 1 : 4});
    case Kind::kDoubleList: {
      std::vector<double> numbers;
      std::size_t start = 0;
      while (start <= value.size()) {
        std::size_t comma = value.find(',', start);
        if (comma == std::string_view::npos) comma = value.size();
        PRIWO_ASSIGN_OR_RETURN(
            const double number,
            ParseDouble(value.substr(start, comma - start), spec.label));
        numbers.push_back(number);
        start = comma + 1;
      }
      return RecordValue(std::move(numbers));
    }
    case Kind::kBool:
      return RecordValue(value == "ON");
    case Kind::kNullableDouble: {
      if (value == "NA") return RecordValue(std::monostate());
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
                             internal::ParseMask(value));
      return RecordValue(std::move(mask));
    }
  }
  return InvalidArgumentError("UNKNOWN FIELD KIND. ABORT.");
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

StatusOr<std::vector<bool>> ParseMask(std::string_view text) {
  // Room for one more base-16 digit without overflow.
  constexpr std::uint64_t kMaxMaskBeforeDigit = 0x0FFFFFFFFFFFFFFFULL;
  text = Trim(text);
  int base = 10;
  if (text.size() > 2 && text[0] == '0') {
    const char prefix =
        static_cast<char>(std::tolower(static_cast<unsigned char>(text[1])));
    if (prefix == 'x') base = 16;
    if (prefix == 'o') base = 8;
    if (prefix == 'b') base = 2;
    if (base != 10) text.remove_prefix(2);
  }
  std::uint64_t mask = 0;
  if (text.empty()) {
    return InvalidArgumentError("INVALID ANTENNA MASK. ABORT.");
  }
  for (char c : text) {
    const int digit =
        std::isdigit(static_cast<unsigned char>(c)) != 0
            ? c - '0'
            : std::tolower(static_cast<unsigned char>(c)) - 'a' + 10;
    if (digit < 0 || digit >= base || mask > kMaxMaskBeforeDigit) {
      return InvalidArgumentError("INVALID ANTENNA MASK \"" +
                                  std::string(text) + "\". ABORT.");
    }
    mask = mask * static_cast<std::uint64_t>(base) +
           static_cast<std::uint64_t>(digit);
  }
  // numpy.binary_repr: the binary digits, "0" for zero.
  std::vector<bool> flags;
  if (mask == 0) flags.push_back(false);
  for (int bit = 63; bit >= 0; --bit) {
    const bool set = ((mask >> static_cast<unsigned>(bit)) & 1U) != 0;
    if (set || !flags.empty()) flags.push_back(set);
  }
  return flags;
}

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
  // Drop the last three characters of the time (sub-millisecond digits).
  const std::string clock =
      time->size() > 3 ? time->substr(0, time->size() - 3) : std::string();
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
    PRIWO_ASSIGN_OR_RETURN(RecordValue value,
                           Convert(*spec, Trim(line.substr(equals + 1))));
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
  PRIWO_RETURN_IF_ERROR(internal::AddBand(header));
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

Status WriteHeader(const std::filesystem::path& /*path*/,
                   const Record& /*header*/) {
  return UnimplementedError("WRITING GMRT HDR FILES IS NOT SUPPORTED. ABORT.");
}

Status WriteAsciiHeader(const std::filesystem::path& /*path*/,
                        const Record& /*header*/) {
  return UnimplementedError("WRITING GMRT AHDR FILES IS NOT SUPPORTED. ABORT.");
}

}  // namespace priwo::gmrt
