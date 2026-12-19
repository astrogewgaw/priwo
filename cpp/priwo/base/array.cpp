// Copyright 2026 The priwo Authors

#include "priwo/base/array.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace priwo {
namespace {

// Elements per chunk when streaming: a multiple of 8, about 1 MiB of float32.
constexpr std::size_t kChunkElements = 262144;

}  // namespace

std::size_t ItemSize(DType dtype) {
  switch (dtype) {
    case DType::kUint8:
    case DType::kInt8:
      return 1;
    case DType::kUint16:
    case DType::kInt16:
      return 2;
    case DType::kFloat32:
      return 4;
    case DType::kFloat64:
    case DType::kComplex64:
      return 8;
  }
  return 1;
}

std::size_t SwapWidth(DType dtype) {
  return dtype == DType::kComplex64 ? 4 : ItemSize(dtype);
}

std::string_view DTypeName(DType dtype) {
  switch (dtype) {
    case DType::kUint8:
      return "uint8";
    case DType::kInt8:
      return "int8";
    case DType::kUint16:
      return "uint16";
    case DType::kInt16:
      return "int16";
    case DType::kFloat32:
      return "float32";
    case DType::kFloat64:
      return "float64";
    case DType::kComplex64:
      return "complex64";
  }
  return "unknown";
}

std::size_t ArrayView::NumElements() const {
  std::size_t count = 1;
  for (std::size_t extent : shape) count *= extent;
  return count;
}

Status WriteElements(const ArrayView& view, std::span<const std::size_t> axes,
                     Endian endian, AtomicOutputFile& file,
                     const ChunkTransform& transform) {
  const std::size_t ndim = view.ndim();
  const std::size_t item = ItemSize(view.dtype);
  const std::size_t total = view.NumElements();
  if (axes.size() != ndim) {
    return InvalidArgumentError("WRONG AXIS ORDER FOR ARRAY. ABORT.");
  }
  if (total == 0) return OkStatus();

  // Odometer over the array indices, in file order. The fastest file axis is
  // handled by an inner loop.
  std::vector<std::size_t> index(ndim, 0);
  const std::size_t inner_axis = axes[ndim - 1];
  const std::size_t inner_extent = view.shape[inner_axis];
  const std::int64_t inner_stride = view.strides[inner_axis];

  std::vector<std::byte> chunk;
  chunk.reserve(kChunkElements * item);
  auto flush = [&]() -> Status {
    if (chunk.empty()) return OkStatus();
    Status status;
    if (transform) {
      status = transform(chunk, file);
    } else {
      SwapWords(chunk, endian == kNativeEndian ? 1 : SwapWidth(view.dtype));
      status = file.Write(chunk.data(), chunk.size());
    }
    chunk.clear();
    return status;
  };

  std::size_t written = 0;
  while (written < total) {
    std::int64_t offset = 0;
    for (std::size_t axis = 0; axis < ndim; ++axis) {
      offset += static_cast<std::int64_t>(index[axis]) * view.strides[axis];
    }
    const std::byte* source = view.data + offset;
    if (std::cmp_equal(inner_stride, item)) {
      chunk.insert(chunk.end(), source, source + inner_extent * item);
    } else {
      for (std::size_t i = 0; i < inner_extent; ++i) {
        const std::byte* element =
            source + static_cast<std::int64_t>(i) * inner_stride;
        chunk.insert(chunk.end(), element, element + item);
      }
    }
    written += inner_extent;
    // Flush whole multiples of 8 elements only, so a transform that packs
    // bits never sees a partial byte, except at the very end.
    if (chunk.size() >= kChunkElements * item) {
      const std::size_t keep = (chunk.size() / item) % 8 * item;
      std::vector<std::byte> tail(
          chunk.end() - static_cast<std::ptrdiff_t>(keep), chunk.end());
      chunk.resize(chunk.size() - keep);
      PRIWO_RETURN_IF_ERROR(flush());
      chunk.assign(tail.begin(), tail.end());
    }
    // Advance the odometer over the outer file axes.
    for (std::size_t k = ndim - 1; k-- > 0;) {
      const std::size_t axis = axes[k];
      if (++index[axis] < view.shape[axis]) break;
      index[axis] = 0;
    }
  }
  return flush();
}

Status ReadElements(InputFile& file, DType dtype, Endian endian,
                    std::span<std::byte> out, std::string_view what) {
  PRIWO_RETURN_IF_ERROR(file.ReadExact(out.data(), out.size(), what));
  if (endian != kNativeEndian) SwapWords(out, SwapWidth(dtype));
  return OkStatus();
}

}  // namespace priwo
