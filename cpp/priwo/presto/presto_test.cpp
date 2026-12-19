// Copyright 2026 The priwo Authors

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <variant>

#include "priwo/base/file.hpp"
#include "priwo/presto/bestprof.hpp"
#include "priwo/presto/inf.hpp"

namespace priwo::presto {
namespace {

std::filesystem::path DataDir() { return PRIWO_TEST_DATA; }

// The output of PRESTO's writeinf() for a radio observation with breaks.
constexpr std::string_view kPrestoInf =
    " Data file name without suffix          =  fake\n"
    " Telescope used                         =  Parkes\n"
    " Instrument used                        =  Multibeam\n"
    " Object being observed                  =  Pulsar\n"
    " J2000 Right Ascension (hh:mm:ss.ssss)  =  00:00:01.0000\n"
    " J2000 Declination     (dd:mm:ss.ssss)  =  -00:00:01.0000\n"
    " Data observed by                       =  Someone\n"
    " Epoch of observation (MJD)             =  59000.000000000000000\n"
    " Barycentered?           (1 yes, 0 no)  =  1\n"
    " Number of bins in the time series      =  16         \n"
    " Width of each time series bin (sec)    =  6.4e-05\n"
    " Any breaks in the data? (1 yes, 0 no)  =  1\n"
    " On/Off bin pair #  1                   =  0          , 14         \n"
    " On/Off bin pair #  2                   =  15         , 15         \n"
    " Type of observation (EM band)          =  Radio\n"
    " Beam diameter (arcsec)                 =  981\n"
    " Dispersion measure (cm-3 pc)           =  42.42\n"
    " Central freq of low channel (MHz)      =  1182.1953125\n"
    " Total bandwidth (MHz)                  =  400\n"
    " Number of channels                     =  1024\n"
    " Channel bandwidth (MHz)                =  0.390625\n"
    " Data analyzed by                       =  Someone else\n"
    " Any additional notes:\n"
    "    Input filterbank samples have 2 bits.\n"
    "\n";

TEST(InfTest, RoundTripsPrestoOutput) {
  const StatusOr<Inf> inf = ParseInf(kPrestoInf);
  ASSERT_TRUE(inf.ok()) << inf.status().message();
  ASSERT_EQ(inf->onoffs.size(), 2U);
  const StatusOr<std::string> back = FormatInf(*inf);
  ASSERT_TRUE(back.ok()) << back.status().message();
  EXPECT_EQ(*back, kPrestoInf);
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
