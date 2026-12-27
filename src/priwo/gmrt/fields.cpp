// Copyright 2026 The priwo Authors

#include "priwo/gmrt/fields.hpp"

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/text.hpp"

namespace priwo::gmrt::internal {
namespace {

// Reads `key`, an integer or a real number, as a finite double.
StatusOr<double> GetNumber(const Record& header, std::string_view key) {
  double number = 0.0;
  if (const auto* real = header.Get<double>(key)) {
    number = *real;
  } else if (const auto* integer = header.Get<std::int64_t>(key)) {
    number = static_cast<double>(*integer);
  } else {
    return WrongType(key);
  }
  if (!std::isfinite(number)) {
    return InvalidArgumentError("VALUE OF KEY \"" + std::string(key) +
                                "\" IS NOT FINITE. ABORT.");
  }
  return number;
}

// The channel width in MHz with its sign, which is negative if channel 0 is
// the top of the band.
StatusOr<double> SignedWidth(const Record& header) {
  PRIWO_ASSIGN_OR_RETURN(const double df, GetNumber(header, "df"));
  if (df < 0) return df;
  PRIWO_ASSIGN_OR_RETURN(const double f0, GetNumber(header, "f0"));
  std::optional<double> fl;
  std::optional<double> fh;
  if (header.Find("fl") != nullptr) {
    PRIWO_ASSIGN_OR_RETURN(fl, GetNumber(header, "fl"));
  }
  if (header.Find("fh") != nullptr) {
    PRIWO_ASSIGN_OR_RETURN(fh, GetNumber(header, "fh"));
  }
  if (fl == f0) return df;
  if (fh == f0) return -df;
  if (fl.has_value() && fh.has_value()) {
    return InvalidArgumentError("f0 IS NEITHER fl NOR fh. ABORT.");
  }
  return df;
}

StatusOr<std::string> FormatMask(const Record& header, std::string_view key) {
  const auto* flags = header.Get<std::vector<bool>>(key);
  if (flags == nullptr) return WrongType(key);
  if (flags->empty() || flags->size() > 64) {
    return InvalidArgumentError("INVALID ANTENNA MASK \"" + std::string(key) +
                                "\". ABORT.");
  }
  std::uint64_t mask = 0;
  for (bool flag : *flags) mask = (mask << 1U) | (flag ? 1U : 0U);
  return StrFormat("0x%llx", static_cast<unsigned long long>(mask));  // NOLINT
}

// Formats the value of `spec`, which `header` has.
StatusOr<std::string> FormatValue(const Record& header, const Spec& spec,
                                  double dt_to_usec) {
  const std::string_view key = spec.name;
  switch (spec.kind) {
    case Kind::kString: {
      const auto* text = header.Get<std::string>(key);
      if (text == nullptr) return WrongType(key);
      return *text;
    }
    case Kind::kNullableInt:
      if (header.Get<std::monostate>(key) != nullptr) return std::string("NA");
      [[fallthrough]];
    case Kind::kInt: {
      const auto* number = header.Get<std::int64_t>(key);
      if (number == nullptr) return WrongType(key);
      // SPOTLIGHT's tools write a space after this number only.
      return std::to_string(*number) + (key == "nbeams" ? " " : "");
    }
    case Kind::kNullableDouble:
      if (header.Get<std::monostate>(key) != nullptr) return std::string("NA");
      [[fallthrough]];
    case Kind::kDouble: {
      PRIWO_ASSIGN_OR_RETURN(double number, GetNumber(header, key));
      if (key == "df") {
        PRIWO_ASSIGN_OR_RETURN(number, SignedWidth(header));
      }
      if (key == "pfbtaps") return FormatShortest(number);
      if (key == "dt") return StrFormat("%.2f", number * dt_to_usec);
      if (key == "f0" || key == "df") number *= kHzPerMhz;
      return StrFormat("%f", number);
    }
    case Kind::kStringList: {
      const auto* items = header.Get<std::vector<std::string>>(key);
      if (items == nullptr) return WrongType(key);
      std::string out;
      for (const std::string& item : *items) {
        if (SplitWhitespace(item).size() != 1 || Trim(item) != item) {
          return InvalidArgumentError("INVALID ANTENNA \"" + item +
                                      "\". ABORT.");
        }
        out += item + " ";
      }
      return out;
    }
    case Kind::kMask:
      return FormatMask(header, key);
    case Kind::kBool: {
      const auto* flag = header.Get<bool>(key);
      if (flag == nullptr) return WrongType(key);
      return std::string(*flag ? "ON " : "OFF ");
    }
    case Kind::kPol:
    case Kind::kDoubleList:
      break;  // Only in the "key : value" header, which is not written.
  }
  return InvalidArgumentError("UNKNOWN FIELD KIND. ABORT.");
}

}  // namespace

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
  if (mask == 0) return std::vector<bool>{false};
  std::vector<bool> flags;
  for (int bit = 63; bit >= 0; --bit) {
    const bool set = ((mask >> static_cast<unsigned>(bit)) & 1U) != 0;
    if (set || !flags.empty()) flags.push_back(set);
  }
  return flags;
}

std::string_view TrimValue(const Spec& spec, std::string_view value) {
  const std::string_view trimmed = Trim(value);
  if (trimmed.empty() || spec.kind != Kind::kString || spec.name == "istdate" ||
      spec.name == "isttime") {
    return trimmed;
  }
  return value.substr(value.find(trimmed));
}

StatusOr<RecordValue> Convert(const Spec& spec, std::string_view value) {
  switch (spec.kind) {
    case Kind::kString:
      return RecordValue(std::string(value));
    case Kind::kNullableInt:
      if (value == "NA") return RecordValue(std::monostate());
      [[fallthrough]];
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
      PRIWO_ASSIGN_OR_RETURN(std::vector<bool> mask, ParseMask(value));
      return RecordValue(std::move(mask));
    }
  }
  return InvalidArgumentError("UNKNOWN FIELD KIND. ABORT.");
}

Status WrongType(std::string_view key) {
  return TypeMismatchError("WRONG TYPE FOR KEY \"" + std::string(key) +
                           "\". ABORT.");
}

Status RequireKeys(const Record& header,
                   std::initializer_list<std::string_view> keys) {
  for (std::string_view key : keys) {
    if (header.Find(key) == nullptr) {
      return InvalidArgumentError("MISSING KEY \"" + std::string(key) +
                                  "\". ABORT.");
    }
  }
  return OkStatus();
}

StatusOr<std::string> FormatLine(const Record& header, const Spec& spec,
                                 double dt_to_usec) {
  PRIWO_ASSIGN_OR_RETURN(const std::string value,
                         FormatValue(header, spec, dt_to_usec));
  // The readers could not read such a line back.
  if (value.find_first_of("=\r\n") != std::string::npos) {
    return InvalidArgumentError("VALUE OF KEY \"" + std::string(spec.name) +
                                "\" HAS A \"=\" OR A LINE BREAK. ABORT.");
  }
  return StrFormat("%-27s= ", std::string(spec.label).c_str()) + value + "\n";
}

}  // namespace priwo::gmrt::internal
