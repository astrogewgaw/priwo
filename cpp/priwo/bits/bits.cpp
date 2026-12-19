// Copyright 2026 The priwo Authors

#include "priwo/bits/bits.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace priwo::bits {
namespace {

// For every byte value, the samples it holds, in order.
template <int nbits, BitOrder order>
struct UnpackTable {
  static constexpr int kPerByte = 8 / nbits;
  std::array<std::array<std::uint8_t, kPerByte>, 256> samples{};

  constexpr UnpackTable() {
    constexpr unsigned kMask = (1U << static_cast<unsigned>(nbits)) - 1U;
    for (unsigned byte = 0; byte < 256; ++byte) {
      for (int i = 0; i < kPerByte; ++i) {
        const auto shift = static_cast<unsigned>(
            order == BitOrder::kLittle ? i * nbits
                                       : (kPerByte - 1 - i) * nbits);
        samples[byte][i] = static_cast<std::uint8_t>((byte >> shift) & kMask);
      }
    }
  }
};

template <int nbits, BitOrder order>
void UnpackKernel(const std::uint8_t* in, std::uint8_t* out,
                  std::ptrdiff_t nbytes, bool parallel) {
  constexpr int kPerByte = 8 / nbits;
  static constexpr UnpackTable<nbits, order> kTable;
  const auto& table = kTable.samples;
#ifdef PRIWO_USE_OPENMP
#pragma omp parallel for if (parallel)
#else
  static_cast<void>(parallel);
#endif
  for (std::ptrdiff_t i = 0; i < nbytes; ++i) {
    const auto& samples = table[in[i]];
    std::copy(samples.begin(), samples.end(), out + i * kPerByte);
  }
}

template <int nbits, BitOrder order>
void PackKernel(const std::uint8_t* in, std::uint8_t* out,
                std::ptrdiff_t nbytes, bool parallel) {
  constexpr int kPerByte = 8 / nbits;
#ifdef PRIWO_USE_OPENMP
#pragma omp parallel for if (parallel)
#else
  static_cast<void>(parallel);
#endif
  for (std::ptrdiff_t i = 0; i < nbytes; ++i) {
    unsigned byte = 0;
    for (int j = 0; j < kPerByte; ++j) {
      const auto shift = static_cast<unsigned>(
          order == BitOrder::kLittle ? j * nbits : (kPerByte - 1 - j) * nbits);
      byte |= static_cast<unsigned>(in[i * kPerByte + j]) << shift;
    }
    out[i] = static_cast<std::uint8_t>(byte);
  }
}

using Kernel = void (*)(const std::uint8_t*, std::uint8_t*, std::ptrdiff_t,
                        bool);

// Indexed by [nbits / 2][order].
constexpr std::array<std::array<Kernel, 2>, 3> kUnpackKernels = {{
    {UnpackKernel<1, BitOrder::kLittle>, UnpackKernel<1, BitOrder::kBig>},
    {UnpackKernel<2, BitOrder::kLittle>, UnpackKernel<2, BitOrder::kBig>},
    {UnpackKernel<4, BitOrder::kLittle>, UnpackKernel<4, BitOrder::kBig>},
}};
constexpr std::array<std::array<Kernel, 2>, 3> kPackKernels = {{
    {PackKernel<1, BitOrder::kLittle>, PackKernel<1, BitOrder::kBig>},
    {PackKernel<2, BitOrder::kLittle>, PackKernel<2, BitOrder::kBig>},
    {PackKernel<4, BitOrder::kLittle>, PackKernel<4, BitOrder::kBig>},
}};

std::size_t OrderIndex(BitOrder order) {
  return order == BitOrder::kLittle ? 0 : 1;
}

}  // namespace

StatusOr<BitOrder> ParseBitOrder(std::string_view name) {
  if (!name.empty() && name.front() == 'l') return BitOrder::kLittle;
  if (!name.empty() && name.front() == 'b') return BitOrder::kBig;
  return InvalidArgumentError("INVALID BITORDER \"" + std::string(name) +
                              "\", EXPECTED \"little\" OR \"big\". ABORT.");
}

Status CheckNbits(int nbits) {
  if (nbits == 1 || nbits == 2 || nbits == 4) return OkStatus();
  return InvalidArgumentError("INVALID NBITS (= " + std::to_string(nbits) +
                              "), EXPECTED 1, 2 OR 4. ABORT.");
}

Status CheckPackable(std::span<const std::uint8_t> samples, int nbits) {
  PRIWO_RETURN_IF_ERROR(CheckNbits(nbits));
  const std::size_t per_byte = 8 / static_cast<std::size_t>(nbits);
  if (samples.size() % per_byte != 0) {
    return InvalidArgumentError(
        "CANNOT PACK " + std::to_string(samples.size()) + " " +
        std::to_string(nbits) + "-BIT SAMPLES INTO WHOLE BYTES. ABORT.");
  }
  const unsigned limit = 1U << static_cast<unsigned>(nbits);
  for (std::uint8_t sample : samples) {
    if (sample >= limit) {
      return InvalidArgumentError("VALUE " + std::to_string(sample) +
                                  " DOES NOT FIT IN " + std::to_string(nbits) +
                                  " BITS. ABORT.");
    }
  }
  return OkStatus();
}

Status Unpack(std::span<const std::uint8_t> in, std::span<std::uint8_t> out,
              int nbits, BitOrder order, bool parallel) {
  PRIWO_RETURN_IF_ERROR(CheckNbits(nbits));
  if (out.size() != UnpackedSize(in.size(), nbits)) {
    return InvalidArgumentError("WRONG OUTPUT SIZE FOR UNPACK. ABORT.");
  }
  kUnpackKernels[static_cast<std::size_t>(nbits / 2)][OrderIndex(order)](
      in.data(), out.data(), static_cast<std::ptrdiff_t>(in.size()), parallel);
  return OkStatus();
}

Status Pack(std::span<const std::uint8_t> in, std::span<std::uint8_t> out,
            int nbits, BitOrder order, bool parallel) {
  PRIWO_RETURN_IF_ERROR(CheckPackable(in, nbits));
  if (out.size() != PackedSize(in.size(), nbits)) {
    return InvalidArgumentError("WRONG OUTPUT SIZE FOR PACK. ABORT.");
  }
  kPackKernels[static_cast<std::size_t>(nbits / 2)][OrderIndex(order)](
      in.data(), out.data(), static_cast<std::ptrdiff_t>(out.size()), parallel);
  return OkStatus();
}

}  // namespace priwo::bits
