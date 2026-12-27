// Copyright 2026 The priwo Authors
//
// The fields of GMRT and SPOTLIGHT text headers: how each is parsed and
// written.

#ifndef PRIWO_GMRT_FIELDS_HPP_
#define PRIWO_GMRT_FIELDS_HPP_

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"

namespace priwo::gmrt::internal {

inline constexpr double kHzPerMhz = 1e6;

enum class Kind {
  kString,
  kInt,
  kDouble,
  kPol,
  kDoubleList,
  kBool,
  kNullableInt,
  kNullableDouble,
  kStringList,
  kMask
};

struct Spec {
  std::string_view label;  // In the file.
  std::string_view name;   // In the record.
  Kind kind;
};

// Parses an antenna mask ("0x...", "0o...", "0b..." or decimal) into one
// flag per binary digit, most significant first.
StatusOr<std::vector<bool>> ParseMask(std::string_view text);

// Drops the whitespace around a value. Real headers have text that ends in a
// space, which is kept so that it can be written back; the date and time are
// not free text, and istdatetime is built from them.
std::string_view TrimValue(const Spec& spec, std::string_view value);

StatusOr<RecordValue> Convert(const Spec& spec, std::string_view value);

Status WrongType(std::string_view key);
Status RequireKeys(const Record& header,
                   std::initializer_list<std::string_view> keys);

// Formats the "key = value" line of `spec`, which `header` has. f0 and df are
// in MHz in the record; `dt_to_usec` converts its dt to microseconds.
StatusOr<std::string> FormatLine(const Record& header, const Spec& spec,
                                 double dt_to_usec);

}  // namespace priwo::gmrt::internal

#endif  // PRIWO_GMRT_FIELDS_HPP_
