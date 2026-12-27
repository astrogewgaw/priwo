// Copyright 2026 The priwo Authors
//
// GMRT headers: the "key : value" header of GMRT raw data (*.raw.hdr) and
// the "key = value" ASCII header (*.ahdr). Frequencies are returned in MHz;
// the derived keys fl, fh, bw and istdatetime are added.

#ifndef PRIWO_GMRT_HEADER_HPP_
#define PRIWO_GMRT_HEADER_HPP_

#include <filesystem>
#include <string>
#include <string_view>

#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"

namespace priwo::gmrt {

StatusOr<Record> ParseHeader(std::string_view text);
StatusOr<Record> ParseAsciiHeader(std::string_view text);

StatusOr<Record> ReadHeader(const std::filesystem::path& path);
StatusOr<Record> ReadAsciiHeader(const std::filesystem::path& path);

// Writing the "key : value" header is not supported yet.
Status WriteHeader(const std::filesystem::path& path, const Record& header);

// Whether `key` affects what `FormatAsciiHeader` writes.
bool IsAsciiKeyWritten(std::string_view key);

// Formats an ASCII header. Fields that are absent are left out, except those
// that `ParseAsciiHeader` requires.
StatusOr<std::string> FormatAsciiHeader(const Record& header);
Status WriteAsciiHeader(const std::filesystem::path& path,
                        const Record& header);

// Shared with the SPOTLIGHT header, which uses the same layout.
namespace internal {

// Adds fl, fh and bw from f0, df and nf, and makes df positive.
Status AddBand(Record& header);

// Adds istdatetime from istdate and isttime.
Status AddDateTime(Record& header);

}  // namespace internal

}  // namespace priwo::gmrt

#endif  // PRIWO_GMRT_HEADER_HPP_
