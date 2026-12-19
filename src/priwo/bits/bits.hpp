// Copyright 2026 The priwo Authors
//
// Packing and unpacking of 1-, 2- and 4-bit samples to and from bytes.
//
// Follows numbits (github.com/telegraphic/numbits) and sigpyproc: unpacking
// uses a 256-entry lookup table per (nbits, bit order). With "little" bit
// order the first sample sits in the least significant bits of each byte, as
// in SIGPROC and PRESTO filterbank files; with "big" it sits in the most
// significant bits, as in numpy.unpackbits.

#ifndef PRIWO_BITS_BITS_HPP_
#define PRIWO_BITS_BITS_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "priwo/base/status.hpp"

namespace priwo::bits {

enum class BitOrder { kLittle, kBig };

// Accepts any string starting with 'l' or 'b' ("little", "big"), as before.
StatusOr<BitOrder> ParseBitOrder(std::string_view name);

// Returns OK if `nbits` is 1, 2 or 4.
Status CheckNbits(int nbits);

// The number of samples held by `nbytes` packed bytes.
inline std::size_t UnpackedSize(std::size_t nbytes, int nbits) {
  return nbytes * 8 / static_cast<std::size_t>(nbits);
}

// The number of bytes needed for `nsamples` samples. Callers must first check
// that `nsamples` fills whole bytes, with `CheckPackable`.
inline std::size_t PackedSize(std::size_t nsamples, int nbits) {
  return nsamples * static_cast<std::size_t>(nbits) / 8;
}

// Checks that `samples` can be packed: whole bytes, and every value below
// 2^nbits.
Status CheckPackable(std::span<const std::uint8_t> samples, int nbits);

// Unpacks `in` into `out`, which must hold `UnpackedSize(in.size(), nbits)`
// samples.
Status Unpack(std::span<const std::uint8_t> in, std::span<std::uint8_t> out,
              int nbits, BitOrder order, bool parallel);

// Packs `in` into `out`, which must hold `PackedSize(in.size(), nbits)`
// bytes. Runs `CheckPackable` first, so nothing is written on failure.
Status Pack(std::span<const std::uint8_t> in, std::span<std::uint8_t> out,
            int nbits, BitOrder order, bool parallel);

}  // namespace priwo::bits

#endif  // PRIWO_BITS_BITS_HPP_
