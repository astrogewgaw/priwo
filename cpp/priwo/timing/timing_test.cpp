// Copyright 2026 The priwo Authors

#include <gtest/gtest.h>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/timing/polycos.hpp"
#include "priwo/timing/toas.hpp"

namespace priwo::timing {
namespace {

std::filesystem::path DataDir() { return PRIWO_TEST_DATA; }

TEST(PolycosTest, RoundTripsTempoOutput) {
  const StatusOr<std::string> text = ReadWholeFile(DataDir() / "test.polycos");
  ASSERT_TRUE(text.ok());
  const StatusOr<std::vector<Polyco>> polycos = ParsePolycos(*text);
  ASSERT_TRUE(polycos.ok()) << polycos.status().message();
  EXPECT_EQ(polycos->size(), 72U);
  const StatusOr<std::string> back = FormatPolycos(*polycos);
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(*back, *text);
}

TEST(ToasTest, RecognisesEveryFormat) {
  struct Case {
    const char* name;
    ToaFormat format;
    std::size_t count;
  };
  for (const Case& test :
       {Case{"toas_tempo2.tim", ToaFormat::kTempo2, 12},
        Case{"toas_princeton.tim", ToaFormat::kPrinceton, 62},
        Case{"toas_parkes.tim", ToaFormat::kParkes, 5163},
        Case{"toas_itoa.tim", ToaFormat::kItoa, 62}}) {
    const StatusOr<std::vector<Toa>> toas =
        ReadToas(DataDir() / test.name, std::nullopt);
    ASSERT_TRUE(toas.ok()) << toas.status().message();
    ASSERT_EQ(toas->size(), test.count) << test.name;
    EXPECT_EQ(toas->front().format, test.format) << test.name;
  }
}

TEST(ToasTest, Tempo2LineRoundTrips) {
  const std::string line =
      "a.ff 1430.000000 53393.561383615118386   0.178  ao  -fe L-wide";
  const StatusOr<std::vector<Toa>> toas =
      ParseToas("FORMAT 1\n" + line + "\n", std::nullopt);
  ASSERT_TRUE(toas.ok());
  const StatusOr<std::string> back = FormatToas(*toas, std::nullopt);
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(*back, "FORMAT 1\n" + line + "\n");
}

}  // namespace
}  // namespace priwo::timing
