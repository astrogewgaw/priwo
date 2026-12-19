// Copyright 2026 The priwo Authors

#include "priwo/bits/bits.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace priwo::bits {
namespace {

TEST(UnpackTest, TwoBitLittleAndBig) {
  const std::vector<std::uint8_t> in = {0b11100100};
  std::vector<std::uint8_t> out(4);
  ASSERT_TRUE(Unpack(in, out, 2, BitOrder::kLittle, false).ok());
  EXPECT_EQ(out, (std::vector<std::uint8_t>{0, 1, 2, 3}));
  ASSERT_TRUE(Unpack(in, out, 2, BitOrder::kBig, false).ok());
  EXPECT_EQ(out, (std::vector<std::uint8_t>{3, 2, 1, 0}));
}

TEST(UnpackTest, OneBit) {
  const std::vector<std::uint8_t> in = {0b00000001};
  std::vector<std::uint8_t> out(8);
  ASSERT_TRUE(Unpack(in, out, 1, BitOrder::kBig, false).ok());
  EXPECT_EQ(out, (std::vector<std::uint8_t>{0, 0, 0, 0, 0, 0, 0, 1}));
}

TEST(PackTest, RoundTripsEveryByte) {
  for (int nbits : {1, 2, 4}) {
    for (BitOrder order : {BitOrder::kLittle, BitOrder::kBig}) {
      std::vector<std::uint8_t> bytes(256);
      for (int i = 0; i < 256; ++i) bytes[i] = static_cast<std::uint8_t>(i);
      std::vector<std::uint8_t> samples(UnpackedSize(bytes.size(), nbits));
      ASSERT_TRUE(Unpack(bytes, samples, nbits, order, true).ok());
      std::vector<std::uint8_t> packed(bytes.size());
      ASSERT_TRUE(Pack(samples, packed, nbits, order, true).ok());
      EXPECT_EQ(packed, bytes);
    }
  }
}

TEST(PackTest, RejectsBadInput) {
  std::vector<std::uint8_t> out(1);
  EXPECT_EQ(
      Pack(std::vector<std::uint8_t>{0, 1, 2}, out, 2, BitOrder::kBig, false)
          .code(),
      StatusCode::kInvalidArgument);
  EXPECT_EQ(
      Pack(std::vector<std::uint8_t>{0, 1, 2, 4}, out, 2, BitOrder::kBig, false)
          .code(),
      StatusCode::kInvalidArgument);
  EXPECT_FALSE(CheckNbits(3).ok());
  EXPECT_FALSE(ParseBitOrder("x").ok());
}

}  // namespace
}  // namespace priwo::bits
