// Copyright 2026 The priwo Authors
//
// SPOTLIGHT beam headers: "key = value" lines like the GMRT ASCII header,
// followed by beam coordinates on lines that start with a space or '#'.

#ifndef PRIWO_SPOTLIGHT_HEADER_HPP_
#define PRIWO_SPOTLIGHT_HEADER_HPP_

#include <filesystem>
#include <string_view>

#include "priwo/base/array.hpp"
#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"

namespace priwo::spotlight {

StatusOr<Record> ParseHeader(std::string_view text);
StatusOr<Record> ReadHeader(const std::filesystem::path& path);

// Not supported yet.
Status WriteHeader(const std::filesystem::path& path, const Record& header);
Status ReadRaw(const std::filesystem::path& path);
Status WriteRaw(const std::filesystem::path& path, const Record& header,
                const ArrayView& data);

}  // namespace priwo::spotlight

#endif  // PRIWO_SPOTLIGHT_HEADER_HPP_
