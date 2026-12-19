// Copyright 2026 The priwo Authors

#include "priwo/timing/residuals.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "priwo/base/file.hpp"

namespace priwo::timing {
namespace {

constexpr std::int64_t kRecordBytes = kResidualColumns * sizeof(double);

}  // namespace

StatusOr<Residuals> ReadResiduals(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string bytes, ReadWholeFile(path));
  const auto* data = reinterpret_cast<const std::byte*>(bytes.data());
  Residuals out;
  bool found = false;
  // A candidate layout must have a 72 at both ends of the first record.
  for (std::size_t marker : {std::size_t{4}, std::size_t{8}}) {
    const std::size_t record = kRecordBytes + 2 * marker;
    if (found || bytes.size() < record) continue;
    for (Endian endian : {Endian::kLittle, Endian::kBig}) {
      auto load = [&](std::size_t offset) -> std::int64_t {
        return marker == 4 ? LoadScalar<std::int32_t>(data + offset, endian)
                           : LoadScalar<std::int64_t>(data + offset, endian);
      };
      if (!found && load(0) == kRecordBytes &&
          load(marker + kRecordBytes) == kRecordBytes) {
        out.endian = endian;
        out.marker_size = marker;
        found = true;
      }
    }
  }
  if (!found) {
    return InvalidArgumentError("NOT A TEMPO RESIDUALS FILE. ABORT.");
  }
  const std::size_t record = kRecordBytes + 2 * out.marker_size;
  if (bytes.size() % record != 0) {
    return DataLossError("INCORRECT RECORD SIZE. ABORT.");
  }
  const std::size_t ntoas = bytes.size() / record;
  out.values.reserve(ntoas * kResidualColumns);
  for (std::size_t i = 0; i < ntoas; ++i) {
    const std::byte* start = data + i * record;
    for (const std::byte* marker :
         {start, start + out.marker_size + kRecordBytes}) {
      const std::int64_t length =
          out.marker_size == 4 ? LoadScalar<std::int32_t>(marker, out.endian)
                               : LoadScalar<std::int64_t>(marker, out.endian);
      if (length != kRecordBytes) {
        return InvalidArgumentError("CORRUPT RECORD MARKER IN RECORD " +
                                    std::to_string(i) + ". ABORT.");
      }
    }
    for (std::size_t j = 0; j < kResidualColumns; ++j) {
      out.values.push_back(LoadScalar<double>(
          start + out.marker_size + j * sizeof(double), out.endian));
    }
  }
  return out;
}

Status WriteResiduals(const std::filesystem::path& path,
                      const Residuals& residuals) {
  if (residuals.values.size() % kResidualColumns != 0) {
    return InvalidArgumentError("RESIDUALS MUST HAVE 9 COLUMNS. ABORT.");
  }
  if (residuals.marker_size != 4 && residuals.marker_size != 8) {
    return InvalidArgumentError("RECORD MARKERS MUST BE 4 OR 8 BYTES. ABORT.");
  }
  std::string out;
  const Endian endian = residuals.endian;
  auto marker = [&] {
    if (residuals.marker_size == 4) {
      AppendScalar(out, static_cast<std::int32_t>(kRecordBytes), endian);
    } else {
      AppendScalar(out, kRecordBytes, endian);
    }
  };
  for (std::size_t i = 0; i < residuals.NumToas(); ++i) {
    marker();
    for (std::size_t j = 0; j < kResidualColumns; ++j) {
      AppendScalar(out, residuals.values[i * kResidualColumns + j], endian);
    }
    marker();
  }
  return WriteWholeFile(path, out);
}

}  // namespace priwo::timing
