// Copyright 2026 The priwo Authors
//
// Python bindings for priwo::bits.

#include "priwo/bits/bits.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/string.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

#include "priwo/bindings/bindings.hpp"
#include "priwo/bindings/convert.hpp"

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

using ByteArray =
    nb::ndarray<const std::uint8_t, nb::c_contig, nb::device::cpu>;

std::span<const std::uint8_t> AsSpan(const ByteArray& x) {
  return {x.data(), x.size()};
}

OutputArray Unpack(const ByteArray& x, int nbits, const std::string& bitorder,
                   bool parallel) {
  ThrowIfError(bits::CheckNbits(nbits));
  const bits::BitOrder order = ValueOrThrow(bits::ParseBitOrder(bitorder));
  const std::size_t size = bits::UnpackedSize(x.size(), nbits);
  OwnedBuffer buffer(size);
  auto bytes = buffer.bytes();
  ThrowIfError(
      bits::Unpack(AsSpan(x),
                   std::span<std::uint8_t>(
                       reinterpret_cast<std::uint8_t*>(bytes.data()), size),
                   nbits, order, parallel));
  return std::move(buffer).Release(DType::kUint8, {size}, {1});
}

OutputArray Pack(const ByteArray& x, int nbits, const std::string& bitorder,
                 bool parallel) {
  const bits::BitOrder order = ValueOrThrow(bits::ParseBitOrder(bitorder));
  ThrowIfError(bits::CheckPackable(AsSpan(x), nbits));
  const std::size_t size = bits::PackedSize(x.size(), nbits);
  OwnedBuffer buffer(size);
  auto bytes = buffer.bytes();
  ThrowIfError(
      bits::Pack(AsSpan(x),
                 std::span<std::uint8_t>(
                     reinterpret_cast<std::uint8_t*>(bytes.data()), size),
                 nbits, order, parallel));
  return std::move(buffer).Release(DType::kUint8, {size}, {1});
}

}  // namespace

void BindBits(nb::module_& m) {
  m.def("unpack", &Unpack, nb::arg("x"), nb::arg("nbits"),
        nb::arg("bitorder") = "big", nb::arg("parallel") = false,
        R"(Unpacks bytes into one uint8 per sample.

With bitorder="little" the first sample sits in the least significant
bits of each byte (SIGPROC, PRESTO); with "big" in the most significant
bits (numpy.unpackbits).

Args:
    x: A C-contiguous uint8 array of packed bytes.
    nbits: Bits per sample: 1, 2 or 4.
    bitorder: "little" or "big".
    parallel: Use OpenMP threads, if priwo was built with OpenMP.

Returns:
    A 1-D uint8 array with x.size * 8 // nbits samples.

Raises:
    ValueError: If nbits or bitorder is invalid.)");
  m.def("pack", &Pack, nb::arg("x"), nb::arg("nbits"),
        nb::arg("bitorder") = "big", nb::arg("parallel") = false,
        R"(Packs uint8 samples into 1-, 2- or 4-bit samples.

Args:
    x: A C-contiguous uint8 array, one sample per element.
    nbits: Bits per sample: 1, 2 or 4.
    bitorder: "little" or "big".
    parallel: Use OpenMP threads, if priwo was built with OpenMP.

Returns:
    A 1-D uint8 array with x.size * nbits // 8 bytes.

Raises:
    ValueError: If nbits or bitorder is invalid, the samples do not fill
        whole bytes, or a value does not fit in nbits bits.)");
}

}  // namespace priwo::bindings
