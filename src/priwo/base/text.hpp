// Copyright 2026 The priwo Authors
//
// Strict text parsing and printf-style formatting, shared by the text formats.

#ifndef PRIWO_BASE_TEXT_HPP_
#define PRIWO_BASE_TEXT_HPP_

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "priwo/base/status.hpp"

#if defined(__GNUC__) || defined(__clang__)
#define PRIWO_PRINTF_FORMAT(format_index, first_arg) \
  __attribute__((format(printf, format_index, first_arg)))
#else
#define PRIWO_PRINTF_FORMAT(format_index, first_arg)
#endif

namespace priwo {

// An epoch kept as an integer day and a fractional day, so that it never
// passes through a single double, which only holds about 0.5 us at MJD 60000.
struct Mjd {
  std::int64_t day = 0;
  double frac = 0.0;
};

// Parses "DDDDD.FFFF..." (or "DDDDD") into an `Mjd`. The fractional digits are
// parsed on their own, so no precision is lost to the integer part. `what`
// names the value in error messages.
StatusOr<Mjd> ParseMjd(std::string_view text, std::string_view what);

// Formats an `Mjd` as "DDDDD.FFFF" with exactly `decimals` fractional digits,
// carrying into the day if the fraction rounds up to 1.
std::string FormatMjd(const Mjd& mjd, int decimals);

// Formats `value` with the fewest significant digits that read back as the
// same double ("%.Ng", N <= 17), like Python's repr().
std::string FormatShortest(double value);

// Formats the fraction of `mjd` with the fewest decimals (at least
// `min_decimals`) that read back as the same double, after the integer day.
std::string FormatMjdShortest(const Mjd& mjd, int min_decimals);

// Parses a whole string as a double (accepting Fortran "D" exponents) or as
// an integer. Leading and trailing whitespace is ignored.
StatusOr<double> ParseDouble(std::string_view text, std::string_view what);
StatusOr<std::int64_t> ParseInt(std::string_view text, std::string_view what);

// Returns `text` without leading and trailing whitespace.
std::string_view Trim(std::string_view text);

// Splits `text` at runs of whitespace, dropping empty fields.
std::vector<std::string_view> SplitWhitespace(std::string_view text);

// Splits `text` into lines, dropping the line terminators ("\n" or "\r\n").
// A final line without a terminator is kept.
std::vector<std::string_view> SplitLines(std::string_view text);

// Whether `text` is one or more decimal digits.
bool AllDigits(std::string_view text);

// Pads `text` with spaces to `width`: aligned left, or aligned right.
std::string Left(std::string_view text, std::size_t width);
std::string Right(std::string_view text, std::size_t width);

// Returns `text` with every "\n" written as "\r\n".
std::string ToCrlf(std::string_view text);

// Whether `frac` is a valid fraction of a day: in [0, 1).
inline bool IsFraction(double frac) { return frac >= 0.0 && frac < 1.0; }

// Returns `text` in upper case (ASCII only).
std::string ToUpper(std::string_view text);

// printf into a std::string. Variadic, like the printf it wraps.
// NOLINTNEXTLINE(modernize-avoid-variadic-functions)
std::string StrFormat(const char* format, ...) PRIWO_PRINTF_FORMAT(1, 2);

}  // namespace priwo

#endif  // PRIWO_BASE_TEXT_HPP_
