// Copyright 2026 The priwo Authors

#include "priwo/base/text.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace priwo {
namespace {

TEST(ParseMjdTest, KeepsAllDigits) {
  const StatusOr<Mjd> mjd = ParseMjd("50025.82216446328543", "TZRMJD");
  ASSERT_TRUE(mjd.ok());
  EXPECT_EQ(mjd->day, 50025);
  EXPECT_DOUBLE_EQ(mjd->frac, 0.82216446328543);
  EXPECT_EQ(FormatMjd(*mjd, 14), "50025.82216446328543");
}

TEST(ParseMjdTest, IntegerOnly) {
  const StatusOr<Mjd> mjd = ParseMjd(" 59000 ", "MJD");
  ASSERT_TRUE(mjd.ok());
  EXPECT_EQ(mjd->day, 59000);
  EXPECT_EQ(mjd->frac, 0.0);
}

TEST(ParseMjdTest, RejectsGarbage) {
  EXPECT_FALSE(ParseMjd("abc", "MJD").ok());
  EXPECT_FALSE(ParseMjd("1.2.3", "MJD").ok());
  EXPECT_FALSE(ParseMjd("", "MJD").ok());
}

TEST(FormatMjdTest, CarriesIntoDay) {
  EXPECT_EQ(FormatMjd(Mjd{59000, 0.9999999999999}, 6), "59001.000000");
}

TEST(ParseDoubleTest, FortranExponent) {
  const StatusOr<double> value = ParseDouble("1.5D-03", "F1");
  ASSERT_TRUE(value.ok());
  EXPECT_DOUBLE_EQ(*value, 1.5e-3);
}

TEST(ParseDoubleTest, RejectsTrailingText) {
  EXPECT_FALSE(ParseDouble("1.5x", "X").ok());
  EXPECT_FALSE(ParseDouble("   ", "X").ok());
}

TEST(ParseIntTest, Works) {
  EXPECT_EQ(*ParseInt(" +42 ", "N"), 42);
  EXPECT_EQ(*ParseInt("-7", "N"), -7);
  EXPECT_FALSE(ParseInt("4.2", "N").ok());
}

TEST(SplitTest, WhitespaceAndLines) {
  EXPECT_EQ(SplitWhitespace("  a b\t c  "),
            (std::vector<std::string_view>{"a", "b", "c"}));
  EXPECT_EQ(SplitLines("a\r\nb\n\nc"),
            (std::vector<std::string_view>{"a", "b", "", "c"}));
}

TEST(StrFormatTest, Formats) {
  EXPECT_EQ(StrFormat("%-5d|%.3f", 12, 1.0), "12   |1.000");
}

}  // namespace
}  // namespace priwo
