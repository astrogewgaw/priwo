// Copyright 2026 The priwo Authors
//
// A minimal, numpy-free description of array data passed to the writers, and
// a helper that streams such data to a file in any axis order.

#ifndef PRIWO_BASE_ARRAY_HPP_
#define PRIWO_BASE_ARRAY_HPP_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "priwo/base/endian.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/status.hpp"

namespace priwo {

// Element types that appear in the supported formats.
enum class DType {
  kUint8,
  kInt8,
  kUint16,
  kInt16,
  kFloat32,
  kFloat64,
  kComplex64,
};

// The size in bytes of one element.
std::size_t ItemSize(DType dtype);

// The width in bytes of the words to byte-swap: a complex64 is two float32.
std::size_t SwapWidth(DType dtype);

// A numpy dtype name, such as "float32", for messages and the bindings.
std::string_view DTypeName(DType dtype);

// A read-only, strided view of native-order array data.
struct ArrayView {
  const std::byte* data = nullptr;
  DType dtype = DType::kUint8;
  std::vector<std::size_t> shape;
  std::vector<std::int64_t> strides;  // In bytes.

  std::size_t ndim() const { return shape.size(); }
  std::size_t NumElements() const;
};

// Streams the elements of `view` to `file`, converted to byte order
// `endian`. `axes` lists the array axes from slowest- to fastest-varying in
// the file, so {1, 0} writes a (nchans, nsamples) array sample-major.
//
// If `transform` is set, each chunk of native-order bytes is passed through
// it instead of being byte-swapped and written directly; the chunk size is
// always a multiple of 8 elements, so 1/2/4-bit packing can be done there.
using ChunkTransform =
    std::function<Status(std::span<const std::byte>, AtomicOutputFile&)>;
Status WriteElements(const ArrayView& view, std::span<const std::size_t> axes,
                     Endian endian, AtomicOutputFile& file,
                     const ChunkTransform& transform = nullptr);

// Reads `out.size()` bytes of elements of type `dtype`, stored in byte order
// `endian`, from `file` into `out` in native order.
Status ReadElements(InputFile& file, DType dtype, Endian endian,
                    std::span<std::byte> out, std::string_view what);

}  // namespace priwo

#endif  // PRIWO_BASE_ARRAY_HPP_
