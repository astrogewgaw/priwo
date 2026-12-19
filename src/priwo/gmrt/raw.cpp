// Copyright 2026 The priwo Authors

#include "priwo/gmrt/raw.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

#include "priwo/base/endian.hpp"
#include "priwo/gmrt/header.hpp"

namespace priwo::gmrt {

std::filesystem::path HeaderPathFor(const std::filesystem::path& path,
                                    HeaderKind kind) {
  std::filesystem::path header = path;
  header += kind == HeaderKind::kHdr ? ".hdr" : ".ahdr";
  return header;
}

StatusOr<RawLayout> PlanRaw(const Record& header, std::uint64_t nbytes) {
  const auto* nbits = header.Get<std::int64_t>("nbits");
  const auto* nf = header.Get<std::int64_t>("nf");
  if (nbits == nullptr || nf == nullptr || *nf < 1) {
    return InvalidArgumentError("INVALID nbits OR nf IN GMRT HEADER. ABORT.");
  }
  RawLayout layout;
  switch (*nbits) {
    case 8:
      layout.dtype = DType::kUint8;
      break;
    case 16:
      layout.dtype = DType::kUint16;
      break;
    case 32:
      layout.dtype = DType::kFloat32;
      break;
    case 64:
      layout.dtype = DType::kFloat64;
      break;
    default:
      return InvalidArgumentError(
          "UNSUPPORTED NBITS (= " + std::to_string(*nbits) +
          ") FOR GMRT RAW DATA. ABORT.");
  }
  layout.nchans = static_cast<std::size_t>(*nf);
  const std::uint64_t row = layout.nchans * ItemSize(layout.dtype);
  if (nbytes % row != 0) {
    return DataLossError("TRUNCATED GMRT RAW DATA. ABORT.");
  }
  layout.nsamples = static_cast<std::size_t>(nbytes / row);
  return layout;
}

Status ReadRaw(InputFile& file, const RawLayout& layout,
               std::span<std::byte> out) {
  // GMRT raw data is written by little-endian machines.
  return ReadElements(file, layout.dtype, Endian::kLittle, out,
                      "GMRT RAW DATA");
}

Status WriteRaw(const std::filesystem::path& path, const Record& header,
                const ArrayView& /*data*/, HeaderKind kind) {
  if (kind == HeaderKind::kHdr) {
    return WriteHeader(HeaderPathFor(path, kind), header);
  }
  return WriteAsciiHeader(HeaderPathFor(path, kind), header);
}

}  // namespace priwo::gmrt
