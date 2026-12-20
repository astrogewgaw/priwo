// Copyright 2026 The priwo Authors
//
// PRESTO "infodata" (*.inf) files, the text sidecars of .dat and .fft files.
//
// Follows PRESTO src/ioinf.c: each line is a 40-column label, '=', two
// spaces and the value; which lines appear depends on the telescope and the
// EM band. The writer reproduces writeinf()'s formats, so a file that PRESTO
// wrote round-trips byte for byte: pre-2014 labels ("(1=yes, 0=no)",
// "(Mhz)") and CRLF line endings are remembered, and the notes are kept
// verbatim.

#ifndef PRIWO_PRESTO_INF_HPP_
#define PRIWO_PRESTO_INF_HPP_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/status.hpp"
#include "priwo/base/text.hpp"

namespace priwo::presto {

// A field value. `std::monostate` marks a key that no .inf line has; the
// writer reports such keys as invalid.
using InfValue =
    std::variant<std::monostate, bool, std::int64_t, double, std::string, Mjd>;

struct InfField {
  std::string name;  // As in the Python dict: "filename", "dm", ...
  InfValue value;
};

using OnOff = std::pair<std::int64_t, std::int64_t>;

struct Inf {
  // Fields in file order. The epoch is the field "mjd", holding an Mjd.
  std::vector<InfField> fields;
  std::vector<OnOff> onoffs;
  // Everything after "    " on the line after "Any additional notes:", up
  // to the final blank line; later lines keep their indentation.
  std::string notes;
  bool legacy_labels = false;  // Write "(1=yes, 0=no)" and "(Mhz)".
  bool crlf = false;           // Lines end in "\r\n".

  const InfValue* Find(std::string_view name) const;
};

// The value type each named field has after reading.
enum class InfKind { kString, kFlag, kInt, kDouble };
std::optional<InfKind> LookupInfName(std::string_view name);

StatusOr<Inf> ParseInf(std::string_view text);
StatusOr<std::string> FormatInf(const Inf& inf);

StatusOr<Inf> ReadInf(const std::filesystem::path& path);
Status WriteInf(const std::filesystem::path& path, const Inf& inf);

// The .inf file next to a .dat or .fft file.
std::filesystem::path InfPathFor(const std::filesystem::path& path);

}  // namespace priwo::presto

#endif  // PRIWO_PRESTO_INF_HPP_
