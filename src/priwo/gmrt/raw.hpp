// Copyright 2026 The priwo Authors
//
// GMRT raw filterbank data: samples in time-major order (for each sample,
// each channel), described by a header next to the data file: "<file>.hdr"
// for readgmrt and "<file>.ahdr" for readgmrt2.

#ifndef PRIWO_GMRT_RAW_HPP_
#define PRIWO_GMRT_RAW_HPP_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

#include "priwo/base/array.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"

namespace priwo::gmrt {

enum class HeaderKind { kHdr, kAhdr };

// The header path for a data file: the data path plus ".hdr" or ".ahdr".
std::filesystem::path HeaderPathFor(const std::filesystem::path& path,
                                    HeaderKind kind);

struct RawLayout {
  DType dtype = DType::kUint8;
  std::size_t nchans = 0;
  std::size_t nsamples = 0;
  std::size_t NumBytes() const { return nchans * nsamples * ItemSize(dtype); }
};

// Plans the read of `nbytes` bytes of data described by `header`.
StatusOr<RawLayout> PlanRaw(const Record& header, std::uint64_t nbytes);

// Reads the data described by `layout` into `out`, in native order.
Status ReadRaw(InputFile& file, const RawLayout& layout,
               std::span<std::byte> out);

// Writing GMRT raw data is not supported yet (its headers cannot be written).
Status WriteRaw(const std::filesystem::path& path, const Record& header,
                const ArrayView& data, HeaderKind kind);

}  // namespace priwo::gmrt

#endif  // PRIWO_GMRT_RAW_HPP_
