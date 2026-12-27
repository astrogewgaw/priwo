// Copyright 2026 The priwo Authors
//
// SPOTLIGHT beam headers: "key = value" lines like the GMRT ASCII header, and
// a table of beam coordinates on lines that start with a space or '#'.
//
// In a record, f0, df, fl, fh and bw are in MHz and dt is in microseconds. The
// file has f0 and df in Hz.

#ifndef PRIWO_SPOTLIGHT_HEADER_HPP_
#define PRIWO_SPOTLIGHT_HEADER_HPP_

#include <filesystem>
#include <string>
#include <string_view>

#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"

namespace priwo::spotlight {

StatusOr<Record> ParseHeader(std::string_view text);
StatusOr<Record> ReadHeader(const std::filesystem::path& path);

// Whether `key` affects what `FormatHeader` writes.
bool IsWritten(std::string_view key);

// Formats a header in the layout of SPOTLIGHT's own tools. Fields that are
// absent are left out, except those that `ParseHeader` requires. The beams are
// those in "beams" or, if it is absent, the one in "coords".
StatusOr<std::string> FormatHeader(const Record& header);
Status WriteHeader(const std::filesystem::path& path, const Record& header);

}  // namespace priwo::spotlight

#endif  // PRIWO_SPOTLIGHT_HEADER_HPP_
