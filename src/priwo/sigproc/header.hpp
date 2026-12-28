// Copyright 2026 The priwo Authors
//
// SIGPROC headers.
//
// A header is a sequence of (key, value) fields between "HEADER_START" and
// "HEADER_END" markers. Strings are stored as an int32 length followed by the
// bytes. The key table follows SIGPROC's read_header.c and send_stuff.c, plus
// the keys added by later tools (PRESTO, sigpyproc, your). Fields keep their
// file order, so a header read and written back is byte-identical.

#ifndef PRIWO_SIGPROC_HEADER_HPP_
#define PRIWO_SIGPROC_HEADER_HPP_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "priwo/base/endian.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/status.hpp"

namespace priwo::sigproc {

// How a key's value is stored.
// kFrequencyTable is the per-channel frequency list that SIGPROC writes as
// "fchannel" values between FREQUENCY_START and FREQUENCY_END; it is stored
// as one field, under the key "frequency_table".
enum class FieldType {
  kInt32,
  kDouble,
  kInt8,
  kString,
  kInt64,
  kFrequencyTable
};

// Returns the type of `key`, or nothing for an unknown key.
std::optional<FieldType> LookupKey(std::string_view key);

using FieldValue = std::variant<std::int32_t, double, std::int8_t, std::string,
                                std::int64_t, std::vector<double>>;

struct Field {
  std::string key;
  FieldValue value;
};

struct Header {
  std::vector<Field> fields;
  Endian endian = Endian::kLittle;
  // The header length in bytes, including both markers. Set by the reader.
  std::uint64_t size = 0;

  // Returns the field called `key`, or nullptr.
  const Field* Find(std::string_view key) const;
  // Returns the value of an integer field (int32 or int8), if present.
  std::optional<std::int64_t> GetInt(std::string_view key) const;
};

// Keys derived by the reader rather than stored in the file. They are
// returned to Python and skipped when writing.
bool IsDerivedKey(std::string_view key);

// Reads a header from the start of `file`, sniffing its byte order. Leaves
// `file` positioned at the first byte after the header.
StatusOr<Header> ReadHeader(InputFile& file);

// Serialises `header`, checking each field's type against the key table.
StatusOr<std::string> SerializeHeader(const Header& header);

// The names for `telescope_id` and `machine_id`: "Unknown" for an ID that has
// no name, and nothing if the header has no ID.
std::optional<std::string> TelescopeName(const Header& header);
std::optional<std::string> MachineName(const Header& header);

// Sky position derived from `src_raj`/`src_dej` (hhmmss.s / ddmmss.s).
struct DerivedPosition {
  std::optional<std::string> rahms;
  std::optional<double> rarad;
  std::optional<double> radeg;
  std::optional<std::string> decdms;
  std::optional<double> decrad;
  std::optional<double> decdeg;
};
DerivedPosition DerivePosition(const Header& header);

}  // namespace priwo::sigproc

#endif  // PRIWO_SIGPROC_HEADER_HPP_
