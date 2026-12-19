// Copyright 2026 The priwo Authors

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <variant>

#include "priwo/base/file.hpp"
#include "priwo/presto/bestprof.hpp"
#include "priwo/presto/inf.hpp"

namespace priwo::presto {
namespace {

std::filesystem::path DataDir() { return PRIWO_TEST_DATA; }

TEST(InfTest, RoundTripsPrestoOutput) {
  for (const char* name : {"test_radio.inf", "test_radio_breaks.inf"}) {
    const StatusOr<std::string> text = ReadWholeFile(DataDir() / name);
    ASSERT_TRUE(text.ok());
    const StatusOr<Inf> inf = ParseInf(*text);
    ASSERT_TRUE(inf.ok()) << inf.status().message();
    const StatusOr<std::string> back = FormatInf(*inf);
    ASSERT_TRUE(back.ok()) << back.status().message();
    EXPECT_EQ(*back, *text) << name;
  }
}

TEST(InfTest, KeepsEpochDigits) {
  const StatusOr<Inf> inf = ReadInf(DataDir() / "test.inf");
  ASSERT_TRUE(inf.ok());
  const auto* mjd = std::get_if<Mjd>(inf->Find("mjd"));
  ASSERT_NE(mjd, nullptr);
  EXPECT_EQ(mjd->day, 59313);
  EXPECT_EQ(FormatMjd(*mjd, 15), "59313.309837974340741");
}

TEST(InfTest, RejectsUnknownLabel) {
  EXPECT_EQ(
      ParseInf(" Bogus label = 3\n Any additional notes:\n").status().code(),
      StatusCode::kInvalidArgument);
}

TEST(BestprofTest, RoundTripsPrestoOutput) {
  const StatusOr<std::string> text = ReadWholeFile(DataDir() / "test.bestprof");
  ASSERT_TRUE(text.ok());
  const StatusOr<Bestprof> bestprof = ParseBestprof(*text);
  ASSERT_TRUE(bestprof.ok()) << bestprof.status().message();
  EXPECT_EQ(bestprof->nbins, 128);
  EXPECT_FALSE(bestprof->bepoch.has_value());
  const StatusOr<std::string> back = FormatBestprof(*bestprof);
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(*back, *text);
}

}  // namespace
}  // namespace priwo::presto
