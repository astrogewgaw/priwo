// Copyright 2026 The priwo Authors

#include "priwo/sigproc/header.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/text.hpp"

namespace priwo::sigproc {
namespace {

constexpr std::string_view kStartFlag = "HEADER_START";
constexpr std::string_view kEndFlag = "HEADER_END";
constexpr std::string_view kTableStart = "FREQUENCY_START";
constexpr std::string_view kTableEnd = "FREQUENCY_END";
constexpr std::string_view kTableKey = "frequency_table";
constexpr double kRadToDeg =
    57.295779513082320876798154814105170332405472466564;
constexpr double kArcsecToRad =
    4.8481368110953599358991410235794797595635330237270e-6;
// A key or string longer than this is taken as a corrupt header.
constexpr std::int32_t kMaxStringLength = 65536;

struct KeyType {
  std::string_view key;
  FieldType type;
};

constexpr std::array kKeyTable = {
    KeyType{"filename", FieldType::kString},
    KeyType{"telescope_id", FieldType::kInt32},
    KeyType{"telescope", FieldType::kString},
    KeyType{"machine_id", FieldType::kInt32},
    KeyType{"machine", FieldType::kString},
    KeyType{"data_type", FieldType::kInt32},
    KeyType{"rawdatafile", FieldType::kString},
    KeyType{"source_name", FieldType::kString},
    KeyType{"barycentric", FieldType::kInt32},
    KeyType{"pulsarcentric", FieldType::kInt32},
    KeyType{"az_start", FieldType::kDouble},
    KeyType{"za_start", FieldType::kDouble},
    KeyType{"src_raj", FieldType::kDouble},
    KeyType{"src_dej", FieldType::kDouble},
    KeyType{"tstart", FieldType::kDouble},
    KeyType{"tsamp", FieldType::kDouble},
    KeyType{"nbits", FieldType::kInt32},
    KeyType{"nsamples", FieldType::kInt32},
    KeyType{"fch1", FieldType::kDouble},
    KeyType{"foff", FieldType::kDouble},
    KeyType{"fchannel", FieldType::kDouble},
    KeyType{"nchans", FieldType::kInt32},
    KeyType{"nifs", FieldType::kInt32},
    KeyType{"refdm", FieldType::kDouble},
    KeyType{"flux", FieldType::kDouble},
    KeyType{"period", FieldType::kDouble},
    KeyType{"nbeams", FieldType::kInt32},
    KeyType{"ibeam", FieldType::kInt32},
    KeyType{"hdrlen", FieldType::kInt32},
    KeyType{"pb", FieldType::kDouble},
    KeyType{"ecc", FieldType::kDouble},
    KeyType{"asini", FieldType::kDouble},
    KeyType{"orig_hdrlen", FieldType::kInt32},
    KeyType{"new_hdrlen", FieldType::kInt32},
    KeyType{"sampsize", FieldType::kInt32},
    KeyType{"bandwidth", FieldType::kDouble},
    KeyType{"fbottom", FieldType::kDouble},
    KeyType{"ftop", FieldType::kDouble},
    KeyType{"obs_date", FieldType::kString},
    KeyType{"obs_time", FieldType::kString},
    KeyType{"signed", FieldType::kInt8},
    KeyType{"accel", FieldType::kDouble},
    KeyType{"nbins", FieldType::kInt32},
    // A C long in SIGPROC: 8 bytes on 64-bit Unix systems.
    KeyType{"npuls", FieldType::kInt64},
    KeyType{"frequency_table", FieldType::kFrequencyTable},
};

constexpr std::array<std::string_view, 10> kDerivedKeys = {
    "size",  "endian", "telescope_name", "machine_name", "rahms",
    "rarad", "radeg",  "decdms",         "decrad",       "decdeg",
};

struct IdName {
  std::int64_t id;
  std::string_view name;
};

// The names in SIGPROC's aliases.c, then those that other programs use for IDs
// that it lacks. The same as in the C++ and Rust versions of priwo.
constexpr std::array<IdName, 21> kTelescopes = {
    IdName{0, "Fake"},     IdName{1, "Arecibo"}, IdName{2, "Ooty"},
    IdName{3, "Nancay"},   IdName{4, "Parkes"},  IdName{5, "Jodrell"},
    IdName{6, "GBT"},      IdName{7, "GMRT"},    IdName{8, "Effelsberg"},
    IdName{9, "140ft"},    IdName{10, "SRT"},    IdName{11, "LOFAR"},
    IdName{12, "VLA"},     IdName{20, "CHIME"},  IdName{21, "FAST"},
    IdName{30, "MWA"},     IdName{40, "NC"},     IdName{41, "NGNC"},
    IdName{64, "MeerKAT"}, IdName{65, "KAT-7"},  IdName{82, "eMerlin"},
};

constexpr std::array<IdName, 25> kMachines = {
    IdName{0, "FAKE"},     IdName{1, "PSPM"},      IdName{2, "WAPP"},
    IdName{3, "AOFTM"},    IdName{4, "BPP"},       IdName{5, "OOTY"},
    IdName{6, "SCAMP"},    IdName{7, "GMRTFB"},    IdName{8, "PULSAR2000"},
    IdName{9, "PARSPEC"},  IdName{10, "BPSR"},     IdName{11, "COBALT"},
    IdName{12, "PDEV"},    IdName{14, "GMRTNEW"},  IdName{20, "CHIME+PSR"},
    IdName{30, "MWA-VCS"}, IdName{31, "MWAX-VCS"}, IdName{32, "MWAX-RTB"},
    IdName{40, "ADU"},     IdName{41, "iTPM"},     IdName{64, "KAT"},
    IdName{65, "KAT-DC2"}, IdName{82, "loft-e"},   IdName{83, "ROACH"},
    IdName{88, "AT-PAF"},
};

std::optional<std::string> NameOf(std::span<const IdName> names,
                                  std::optional<std::int64_t> id) {
  if (!id) return std::nullopt;
  for (const IdName& entry : names) {
    if (entry.id == *id) return std::string(entry.name);
  }
  return "Unknown";
}

// Reads a length-prefixed string. `what` describes it for error messages.
StatusOr<std::string> ReadString(InputFile& file, Endian endian) {
  std::int32_t length = 0;
  PRIWO_RETURN_IF_ERROR(file.ReadExact(&length, sizeof(length), "SIGPROC HDR"));
  length = ToFromEndian(length, endian);
  if (length < 0 || length > kMaxStringLength ||
      static_cast<std::uint64_t>(length) > file.Remaining()) {
    return DataLossError("UNEXPECTED END OF SIGPROC HDR. ABORT.");
  }
  std::string text(static_cast<std::size_t>(length), '\0');
  PRIWO_RETURN_IF_ERROR(
      file.ReadExact(text.data(), text.size(), "SIGPROC HDR"));
  return text;
}

template <typename T>
StatusOr<T> ReadScalar(InputFile& file, Endian endian) {
  T value;
  PRIWO_RETURN_IF_ERROR(file.ReadExact(&value, sizeof(value), "SIGPROC HDR"));
  return ToFromEndian(value, endian);
}

void AppendString(std::string& out, std::string_view text, Endian endian) {
  AppendScalar(out, static_cast<std::int32_t>(text.size()), endian);
  out.append(text);
}

// Splits |value| (hhmmss.s or ddmmss.s) into its three components.
std::array<double, 3> SplitSexagesimal(double value) {
  const double xx = std::fabs(value);
  const double dd = std::floor(xx / 10000.0);
  const double mm = std::floor((xx - dd * 10000.0) / 100.0);
  const double ss = xx - dd * 10000.0 - mm * 100.0;
  return {dd, mm, ss};
}

std::optional<double> GetDouble(const Header& header, std::string_view key) {
  const Field* field = header.Find(key);
  if (field == nullptr) return std::nullopt;
  if (const auto* value = std::get_if<double>(&field->value)) return *value;
  return std::nullopt;
}

}  // namespace

std::optional<FieldType> LookupKey(std::string_view key) {
  for (const KeyType& entry : kKeyTable) {
    if (entry.key == key) return entry.type;
  }
  return std::nullopt;
}

bool IsDerivedKey(std::string_view key) {
  for (std::string_view derived : kDerivedKeys) {
    if (derived == key) return true;
  }
  return false;
}

const Field* Header::Find(std::string_view key) const {
  for (const Field& field : fields) {
    if (field.key == key) return &field;
  }
  return nullptr;
}

std::optional<std::int64_t> Header::GetInt(std::string_view key) const {
  const Field* field = Find(key);
  if (field == nullptr) return std::nullopt;
  if (const auto* value = std::get_if<std::int32_t>(&field->value)) {
    return *value;
  }
  if (const auto* value = std::get_if<std::int8_t>(&field->value)) {
    return *value;
  }
  return std::nullopt;
}

StatusOr<Header> ReadHeader(InputFile& file) {
  Header header;
  // Sniff the byte order from the length of "HEADER_START".
  std::int32_t raw_length = 0;
  PRIWO_RETURN_IF_ERROR(
      file.ReadExact(&raw_length, sizeof(raw_length), "SIGPROC HDR"));
  bool found = false;
  for (Endian endian : {Endian::kLittle, Endian::kBig}) {
    if (ToFromEndian(raw_length, endian) ==
        static_cast<std::int32_t>(kStartFlag.size())) {
      header.endian = endian;
      found = true;
      break;
    }
  }
  if (!found) return InvalidArgumentError("NOT A VALID SIGPROC HDR. ABORT.");
  std::string start(kStartFlag.size(), '\0');
  PRIWO_RETURN_IF_ERROR(
      file.ReadExact(start.data(), start.size(), "SIGPROC HDR"));
  if (start != kStartFlag) {
    return InvalidArgumentError("NOT A VALID SIGPROC HDR. ABORT.");
  }

  const Endian endian = header.endian;
  while (true) {
    PRIWO_ASSIGN_OR_RETURN(std::string key, ReadString(file, endian));
    if (key == kEndFlag) break;
    if (key == kTableEnd) continue;
    if (key == kTableStart) {
      // "fchannel" values follow until FREQUENCY_END.
      std::vector<double> table;
      while (true) {
        PRIWO_ASSIGN_OR_RETURN(std::string inner, ReadString(file, endian));
        if (inner == kTableEnd) break;
        if (inner != "fchannel") {
          return InvalidArgumentError("INVALID KEY \"" + inner +
                                      "\" IN SIGPROC FREQUENCY TABLE. ABORT.");
        }
        PRIWO_ASSIGN_OR_RETURN(const double frequency,
                               ReadScalar<double>(file, endian));
        table.push_back(frequency);
      }
      header.fields.push_back({std::string(kTableKey), std::move(table)});
      continue;
    }
    const std::optional<FieldType> type = LookupKey(key);
    if (!type.has_value() || *type == FieldType::kFrequencyTable) {
      return InvalidArgumentError("INVALID KEY \"" + key +
                                  "\" IN SIGPROC HDR. ABORT.");
    }
    Field field{std::move(key), 0};
    switch (*type) {
      case FieldType::kInt32: {
        PRIWO_ASSIGN_OR_RETURN(field.value,
                               ReadScalar<std::int32_t>(file, endian));
        break;
      }
      case FieldType::kDouble: {
        PRIWO_ASSIGN_OR_RETURN(field.value, ReadScalar<double>(file, endian));
        break;
      }
      case FieldType::kInt8: {
        PRIWO_ASSIGN_OR_RETURN(field.value,
                               ReadScalar<std::int8_t>(file, endian));
        break;
      }
      case FieldType::kString: {
        PRIWO_ASSIGN_OR_RETURN(field.value, ReadString(file, endian));
        break;
      }
      case FieldType::kInt64: {
        PRIWO_ASSIGN_OR_RETURN(field.value,
                               ReadScalar<std::int64_t>(file, endian));
        break;
      }
      case FieldType::kFrequencyTable:
        break;  // Handled above.
    }
    header.fields.push_back(std::move(field));
  }
  header.size = file.position();
  return header;
}

StatusOr<std::string> SerializeHeader(const Header& header) {
  const Endian endian = header.endian;
  std::string out;
  AppendString(out, kStartFlag, endian);
  for (const Field& field : header.fields) {
    const std::optional<FieldType> type = LookupKey(field.key);
    if (!type.has_value()) {
      return InvalidArgumentError("INVALID KEY \"" + field.key +
                                  "\" FOR SIGPROC HDR. ABORT.");
    }
    if (static_cast<std::size_t>(*type) != field.value.index()) {
      return TypeMismatchError("WRONG TYPE FOR KEY \"" + field.key +
                               "\" IN SIGPROC HDR. ABORT.");
    }
    if (const auto* table = std::get_if<std::vector<double>>(&field.value)) {
      AppendString(out, kTableStart, endian);
      for (double frequency : *table) {
        AppendString(out, "fchannel", endian);
        AppendScalar(out, frequency, endian);
      }
      AppendString(out, kTableEnd, endian);
      continue;
    }
    AppendString(out, field.key, endian);
    std::visit(
        [&](const auto& value) {
          using T = std::decay_t<decltype(value)>;
          if constexpr (std::is_same_v<T, std::string>) {
            AppendString(out, value, endian);
          } else if constexpr (!std::is_same_v<T, std::vector<double>>) {
            AppendScalar(out, value, endian);
          }
        },
        field.value);
  }
  AppendString(out, kEndFlag, endian);
  return out;
}

std::optional<std::string> TelescopeName(const Header& header) {
  return NameOf(kTelescopes, header.GetInt("telescope_id"));
}

std::optional<std::string> MachineName(const Header& header) {
  return NameOf(kMachines, header.GetInt("machine_id"));
}

DerivedPosition DerivePosition(const Header& header) {
  DerivedPosition position;
  if (const std::optional<double> dec = GetDouble(header, "src_dej")) {
    const double sign = *dec < 0 ? -1.0 : 1.0;
    const auto [dd, mm, ss] = SplitSexagesimal(*dec);
    position.decdms = StrFormat("%.0fd%.0fm%.10fs", sign * dd, mm, ss);
    position.decrad = sign * kArcsecToRad * (60.0 * (60.0 * dd + mm) + ss);
    position.decdeg = *position.decrad * kRadToDeg;
  }
  if (const std::optional<double> ra = GetDouble(header, "src_raj")) {
    const auto [dd, mm, ss] = SplitSexagesimal(*ra);
    position.rahms = StrFormat("%.0fh%.0fm%.10fs", dd, mm, ss);
    position.rarad = 15.0 * kArcsecToRad * (60.0 * (60.0 * dd + mm) + ss);
    position.radeg = *position.rarad * kRadToDeg;
  }
  return position;
}

}  // namespace priwo::sigproc
