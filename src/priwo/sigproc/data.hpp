// Copyright 2026 The priwo Authors
//
// SIGPROC filterbank (*.fil) and time series (*.tim) payloads.
//
// Samples follow the header directly, in time-major order: for each sample,
// each IF, each channel. 1-, 2- and 4-bit samples are packed with the first
// sample in the least significant bits ("little" bit order).

#ifndef PRIWO_SIGPROC_DATA_HPP_
#define PRIWO_SIGPROC_DATA_HPP_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

#include "priwo/base/array.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/status.hpp"
#include "priwo/sigproc/header.hpp"

namespace priwo::sigproc {

// The element type that `header` implies, from `nbits` and `signed`.
// 1-, 2- and 4-bit data is returned unpacked, as uint8.
StatusOr<DType> SampleDType(const Header& header);

// What a reader is about to read.
struct PayloadLayout {
  int nbits = 8;
  DType dtype = DType::kUint8;
  std::size_t nchans = 1;
  std::size_t nifs = 1;
  std::size_t nsamples = 0;

  // The number of elements and bytes of the unpacked, native-order array.
  std::size_t NumElements() const { return nsamples * nifs * nchans; }
  std::size_t NumBytes() const { return NumElements() * ItemSize(dtype); }
};

// Plans the read of the `payload_bytes` bytes after a filterbank header.
StatusOr<PayloadLayout> PlanFilterbank(const Header& header,
                                       std::uint64_t payload_bytes);

// Plans the read of the `payload_bytes` bytes after a time series header.
StatusOr<PayloadLayout> PlanTimeSeries(const Header& header,
                                       std::uint64_t payload_bytes);

// Reads the payload described by `layout` into `out`, which must hold
// `layout.NumBytes()` bytes. The result is native-order and unpacked.
Status ReadPayload(InputFile& file, const Header& header,
                   const PayloadLayout& layout, std::span<std::byte> out);

// Writes a filterbank file. `data` has shape (nchans, nsamples), or
// (nifs, nchans, nsamples) when the header has nifs > 1.
Status WriteFilterbank(const std::filesystem::path& path, const Header& header,
                       const ArrayView& data);

// Writes a time series file. `data` has shape (nsamples,).
Status WriteTimeSeries(const std::filesystem::path& path, const Header& header,
                       const ArrayView& data);

}  // namespace priwo::sigproc

#endif  // PRIWO_SIGPROC_DATA_HPP_
