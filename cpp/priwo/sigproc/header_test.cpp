// Copyright 2026 The priwo Authors

#include "priwo/sigproc/header.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <string>

#include "priwo/base/file.hpp"

namespace priwo::sigproc {
namespace {

std::filesystem::path DataDir() { return PRIWO_TEST_DATA; }

TEST(HeaderTest, ReadsAndReserializesIdentically) {
  for (const char* name : {"test.fil", "test_2bit.fil", "test_f32.tim"}) {
    StatusOr<InputFile> file = InputFile::Open(DataDir() / name);
    ASSERT_TRUE(file.ok()) << name;
    const StatusOr<Header> header = ReadHeader(*file);
    ASSERT_TRUE(header.ok()) << header.status().message();
    const StatusOr<std::string> bytes = SerializeHeader(*header);
    ASSERT_TRUE(bytes.ok());
    const StatusOr<std::string> original = ReadWholeFile(DataDir() / name);
    ASSERT_TRUE(original.ok());
    EXPECT_EQ(*bytes, original->substr(0, header->size)) << name;
  }
}

TEST(HeaderTest, KnownValues) {
  StatusOr<InputFile> file = InputFile::Open(DataDir() / "test_2bit.fil");
  ASSERT_TRUE(file.ok());
  const StatusOr<Header> header = ReadHeader(*file);
  ASSERT_TRUE(header.ok());
  EXPECT_EQ(header->GetInt("nchans"), 832);
  EXPECT_EQ(header->GetInt("nbits"), 2);
  EXPECT_EQ(header->size, 351U);
  EXPECT_EQ(header->endian, Endian::kLittle);
  EXPECT_EQ(DerivePosition(*header).rahms, "5h34m31.9000000000s");
}

TEST(HeaderTest, BigEndianRoundTrip) {
  Header header;
  header.endian = Endian::kBig;
  header.fields.push_back({"nchans", std::int32_t{16}});
  header.fields.push_back({"tsamp", 6.4e-5});
  header.fields.push_back({"source_name", std::string("J0000+0000")});
  const StatusOr<std::string> bytes = SerializeHeader(header);
  ASSERT_TRUE(bytes.ok());
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / "priwo_header_test.hdr";
  ASSERT_TRUE(WriteWholeFile(path, *bytes).ok());
  StatusOr<InputFile> file = InputFile::Open(path);
  ASSERT_TRUE(file.ok());
  const StatusOr<Header> back = ReadHeader(*file);
  ASSERT_TRUE(back.ok());
  EXPECT_EQ(back->endian, Endian::kBig);
  EXPECT_EQ(back->GetInt("nchans"), 16);
  std::filesystem::remove(path);
}

TEST(HeaderTest, RejectsUnknownAndMistypedKeys) {
  Header header;
  header.fields.push_back({"bogus", std::int32_t{1}});
  EXPECT_EQ(SerializeHeader(header).status().code(),
            StatusCode::kInvalidArgument);
  header.fields = {{"nchans", 1.5}};
  EXPECT_EQ(SerializeHeader(header).status().code(), StatusCode::kTypeMismatch);
}

}  // namespace
}  // namespace priwo::sigproc
