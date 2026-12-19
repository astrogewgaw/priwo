// Copyright 2026 The priwo Authors
//
// Byte-order helpers.

#ifndef PRIWO_BASE_ENDIAN_HPP_
#define PRIWO_BASE_ENDIAN_HPP_

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include "priwo/base/status.hpp"

namespace priwo {

// The byte order of a binary file.
enum class Endian { kLittle, kBig };

inline constexpr Endian kNativeEndian =
    std::endian::native == std::endian::little ? Endian::kLittle : Endian::kBig;

// Returns "little" or "big", the spelling used in `meta["endian"]`.
inline std::string_view EndianName(Endian endian) {
  return endian == Endian::kLittle ? "little" : "big";
}

// Parses "little" or "big".
inline StatusOr<Endian> ParseEndian(std::string_view name) {
  if (name == "little") return Endian::kLittle;
  if (name == "big") return Endian::kBig;
  return InvalidArgumentError("INVALID ENDIAN \"" + std::string(name) +
                              "\", EXPECTED \"little\" OR \"big\". ABORT.");
}

// Reverses the bytes of a trivially copyable value.
template <typename T>
  requires std::is_trivially_copyable_v<T>
T ByteSwap(T value) {
  auto bytes = std::bit_cast<std::array<std::byte, sizeof(T)>>(value);
  std::reverse(bytes.begin(), bytes.end());
  return std::bit_cast<T>(bytes);
}

// Reverses each `width`-byte word of `bytes` in place.
inline void SwapWords(std::span<std::byte> bytes, std::size_t width) {
  if (width <= 1) return;
  for (std::size_t i = 0; i + width <= bytes.size(); i += width) {
    std::reverse(bytes.begin() + static_cast<std::ptrdiff_t>(i),
                 bytes.begin() + static_cast<std::ptrdiff_t>(i + width));
  }
}

// Converts a value between native order and `endian`. The conversion is its
// own inverse, so it serves for both reading and writing.
template <typename T>
T ToFromEndian(T value, Endian endian) {
  return endian == kNativeEndian ? value : ByteSwap(value);
}

// Appends the bytes of `value`, in byte order `endian`, to `out`.
template <typename T>
void AppendScalar(std::string& out, T value, Endian endian) {
  value = ToFromEndian(value, endian);
  std::array<char, sizeof(T)> buffer{};
  std::memcpy(buffer.data(), &value, sizeof(T));
  out.append(buffer.data(), buffer.size());
}

// Reads a `T` stored in byte order `endian` from the start of `bytes`, which
// must hold at least `sizeof(T)` bytes.
template <typename T>
T LoadScalar(const std::byte* bytes, Endian endian) {
  T value;
  std::memcpy(&value, bytes, sizeof(T));
  return ToFromEndian(value, endian);
}

}  // namespace priwo

#endif  // PRIWO_BASE_ENDIAN_HPP_
