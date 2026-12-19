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

#include "bindings/bindings.hpp"
#include "bindings/convert.hpp"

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
        "Unpack 1-, 2- or 4-bit samples from bytes into a uint8 array.");
  m.def("pack", &Pack, nb::arg("x"), nb::arg("nbits"),
        nb::arg("bitorder") = "big", nb::arg("parallel") = false,
        "Pack uint8 samples into 1-, 2- or 4-bit samples.");
}

}  // namespace priwo::bindings
