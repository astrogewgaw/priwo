// Copyright 2026 The priwo Authors

#include "priwo/base/text.hpp"

#include <locale.h>  // NOLINT(modernize-deprecated-headers): newlocale.
#ifdef __APPLE__
#include <xlocale.h>
#endif

#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace priwo {
namespace {

bool IsSpace(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}

std::string ParseError(std::string_view text, std::string_view kind,
                       std::string_view what) {
  return "CANNOT PARSE \"" + std::string(text) + "\" AS " + std::string(kind) +
         " FOR " + ToUpper(what) + ". ABORT.";
}

// Makes strtod and printf use '.' in this thread, whatever locale the program
// has set, for as long as it lives.
class NumericCLocale {
 public:
#ifdef _WIN32
  NumericCLocale()
      : mode_(_configthreadlocale(_ENABLE_PER_THREAD_LOCALE)),
        old_(setlocale(LC_NUMERIC, nullptr)) {
    setlocale(LC_NUMERIC, "C");
  }
  ~NumericCLocale() {
    setlocale(LC_NUMERIC, old_.c_str());
    _configthreadlocale(mode_);
  }
#else
  NumericCLocale() {
    static const locale_t kCLocale =
        newlocale(LC_ALL_MASK, "C", static_cast<locale_t>(nullptr));
    old_ = uselocale(kCLocale);
  }
  ~NumericCLocale() { uselocale(old_); }
#endif
  NumericCLocale(const NumericCLocale&) = delete;
  NumericCLocale& operator=(const NumericCLocale&) = delete;

 private:
#ifdef _WIN32
  int mode_;
  std::string old_;
#else
  locale_t old_;
#endif
};

double StrToDouble(const std::string& text, char** end) {
  const NumericCLocale locale;
  return std::strtod(text.c_str(), end);
}

}  // namespace

bool AllDigits(std::string_view text) {
  if (text.empty()) return false;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
  }
  return true;
}

std::string Left(std::string_view text, std::size_t width) {
  std::string out(text);
  if (out.size() < width) out.resize(width, ' ');
  return out;
}

std::string Right(std::string_view text, std::size_t width) {
  if (text.size() >= width) return std::string(text);
  return std::string(width - text.size(), ' ') + std::string(text);
}

std::string ToCrlf(std::string_view text) {
  std::string out;
  for (char c : text) {
    if (c == '\n') out += '\r';
    out += c;
  }
  return out;
}

std::string_view Trim(std::string_view text) {
  while (!text.empty() && IsSpace(text.front())) text.remove_prefix(1);
  while (!text.empty() && IsSpace(text.back())) text.remove_suffix(1);
  return text;
}

std::vector<std::string_view> SplitWhitespace(std::string_view text) {
  std::vector<std::string_view> fields;
  std::size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && IsSpace(text[i])) ++i;
    const std::size_t start = i;
    while (i < text.size() && !IsSpace(text[i])) ++i;
    if (i > start) fields.push_back(text.substr(start, i - start));
  }
  return fields;
}

std::vector<std::string_view> SplitLines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    lines.push_back(line);
    start = end + 1;
  }
  return lines;
}

std::string ToUpper(std::string_view text) {
  std::string upper(text);
  for (char& c : upper) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return upper;
}

StatusOr<double> ParseDouble(std::string_view text, std::string_view what) {
  const std::string_view trimmed = Trim(text);
  std::string buffer(trimmed);
  for (char& c : buffer) {
    if (c == 'D' || c == 'd') c = 'E';
  }
  if (buffer.empty()) {
    return InvalidArgumentError(ParseError(text, "A NUMBER", what));
  }
  // strtod is used rather than std::from_chars because floating-point
  // from_chars is still missing from some standard libraries (libc++).
  char* end = nullptr;
  errno = 0;
  const double value = StrToDouble(buffer, &end);
  if (end != buffer.c_str() + buffer.size()) {
    return InvalidArgumentError(ParseError(text, "A NUMBER", what));
  }
  if (errno == ERANGE && std::isinf(value)) {
    return InvalidArgumentError(ParseError(text, "A FINITE NUMBER", what));
  }
  return value;
}

StatusOr<std::int64_t> ParseInt(std::string_view text, std::string_view what) {
  std::string_view trimmed = Trim(text);
  if (!trimmed.empty() && trimmed.front() == '+') trimmed.remove_prefix(1);
  std::int64_t value = 0;
  const char* end = trimmed.data() + trimmed.size();
  // `end` bounds the range, so no NUL terminator is needed.
  const auto [ptr, error] = std::from_chars(
      trimmed.data(), end,  // NOLINT(bugprone-suspicious-stringview-data-usage)
      value);
  if (trimmed.empty() || error != std::errc() || ptr != end) {
    return InvalidArgumentError(ParseError(text, "AN INTEGER", what));
  }
  return value;
}

StatusOr<Mjd> ParseMjd(std::string_view text, std::string_view what) {
  const std::string_view trimmed = Trim(text);
  const std::size_t dot = trimmed.find('.');
  const std::string_view day_text = trimmed.substr(0, dot);
  const std::string_view frac_text = dot == std::string_view::npos
                                         ? std::string_view()
                                         : trimmed.substr(dot + 1);
  if (!AllDigits(day_text) || (!frac_text.empty() && !AllDigits(frac_text))) {
    return InvalidArgumentError(ParseError(text, "AN MJD", what));
  }
  Mjd mjd;
  PRIWO_ASSIGN_OR_RETURN(mjd.day, ParseInt(day_text, what));
  if (!frac_text.empty()) {
    PRIWO_ASSIGN_OR_RETURN(mjd.frac,
                           ParseDouble("0." + std::string(frac_text), what));
  }
  return mjd;
}

std::string FormatMjd(const Mjd& mjd, int decimals) {
  std::int64_t day = mjd.day;
  std::string frac = StrFormat("%.*f", decimals, mjd.frac);
  // "%.Nf" of a value in [0, 1) is "0.xxx" or, after rounding up, "1.000".
  if (frac[0] == '1') ++day;
  std::string out = std::to_string(day);
  if (decimals > 0) out += frac.substr(1);
  return out;
}

std::string FormatShortest(double value) {
  for (int digits = 1; digits <= 17; ++digits) {
    std::string text = StrFormat("%.*g", digits, value);
    char* end = nullptr;
    if (StrToDouble(text, &end) == value) return text;
  }
  return StrFormat("%.17g", value);
}

std::string FormatMjdShortest(const Mjd& mjd, int min_decimals) {
  for (int decimals = min_decimals; decimals <= 17; ++decimals) {
    const std::string frac = StrFormat("%.*f", decimals, mjd.frac);
    char* end = nullptr;
    if (StrToDouble(frac, &end) == mjd.frac) {
      return FormatMjd(mjd, decimals);
    }
  }
  return FormatMjd(mjd, 17);
}

// A printf wrapper must be variadic.
// NOLINTNEXTLINE(modernize-avoid-variadic-functions)
std::string StrFormat(const char* format, ...) {
  const NumericCLocale locale;
  std::va_list args;
  va_start(args, format);
  std::va_list copy;
  va_copy(copy, args);
  const int size = std::vsnprintf(nullptr, 0, format, copy);
  va_end(copy);
  std::string out(size > 0 ? static_cast<std::size_t>(size) : 0, '\0');
  if (size > 0) std::vsnprintf(out.data(), out.size() + 1, format, args);
  va_end(args);
  return out;
}

}  // namespace priwo
