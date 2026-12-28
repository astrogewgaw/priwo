// Copyright 2026 The priwo Authors

#include "priwo/sigproc/data.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "priwo/bits/bits.hpp"

namespace priwo::sigproc {
namespace {

bool IsPacked(int nbits) { return nbits == 1 || nbits == 2 || nbits == 4; }

StatusOr<int> GetNbits(const Header& header) {
  const std::optional<std::int64_t> nbits = header.GetInt("nbits");
  if (!nbits.has_value()) {
    return InvalidArgumentError("SIGPROC HDR HAS NO \"nbits\". ABORT.");
  }
  return static_cast<int>(*nbits);
}

// Returns the value of a positive count such as nchans, or `fallback` when
// the key is absent.
StatusOr<std::size_t> GetCount(const Header& header, const char* key,
                               std::optional<std::size_t> fallback) {
  const std::optional<std::int64_t> value = header.GetInt(key);
  if (!value.has_value()) {
    if (fallback.has_value()) return *fallback;
    return InvalidArgumentError(std::string("SIGPROC HDR HAS NO \"") + key +
                                "\". ABORT.");
  }
  if (*value < 1) {
    return InvalidArgumentError(std::string("INVALID ") + key +
                                " (= " + std::to_string(*value) +
                                ") IN SIGPROC HDR. ABORT.");
  }
  return static_cast<std::size_t>(*value);
}

// Validates the parts common to both writers.
Status CheckData(const Header& header, const ArrayView& data) {
  if (data.NumElements() == 0) {
    return InvalidArgumentError("NO DATA TO WRITE. ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(const DType dtype, SampleDType(header));
  if (data.dtype != dtype) {
    return TypeMismatchError("DATA OF WRONG TYPE. ABORT.");
  }
  return OkStatus();
}

Status WritePayload(const std::filesystem::path& path, const Header& header,
                    const ArrayView& data, std::span<const std::size_t> axes) {
  PRIWO_ASSIGN_OR_RETURN(const int nbits, GetNbits(header));
  if (IsPacked(nbits) &&
      data.NumElements() * static_cast<std::size_t>(nbits) % 8 != 0) {
    return InvalidArgumentError(
        "CANNOT PACK " + std::to_string(data.NumElements()) + " " +
        std::to_string(nbits) + "-BIT SAMPLES INTO WHOLE BYTES. ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(const std::string serialized, SerializeHeader(header));
  PRIWO_ASSIGN_OR_RETURN(AtomicOutputFile file, AtomicOutputFile::Create(path));
  PRIWO_RETURN_IF_ERROR(file.Write(serialized));
  ChunkTransform pack = nullptr;
  if (IsPacked(nbits)) {
    pack = [nbits](std::span<const std::byte> chunk,
                   AtomicOutputFile& out) -> Status {
      const std::span<const std::uint8_t> samples(
          reinterpret_cast<const std::uint8_t*>(chunk.data()), chunk.size());
      std::vector<std::uint8_t> packed(bits::PackedSize(samples.size(), nbits));
      PRIWO_RETURN_IF_ERROR(bits::Pack(samples, packed, nbits,
                                       bits::BitOrder::kLittle,
                                       /*parallel=*/false));
      return out.Write(packed.data(), packed.size());
    };
  }
  PRIWO_RETURN_IF_ERROR(WriteElements(data, axes, header.endian, file, pack));
  return file.Commit();
}

}  // namespace

StatusOr<DType> SampleDType(const Header& header) {
  PRIWO_ASSIGN_OR_RETURN(const int nbits, GetNbits(header));
  const bool is_signed = header.GetInt("signed").value_or(0) != 0;
  switch (nbits) {
    case 1:
    case 2:
    case 4:
      return DType::kUint8;
    case 8:
      return is_signed ? DType::kInt8 : DType::kUint8;
    case 16:
      return is_signed ? DType::kInt16 : DType::kUint16;
    case 32:
      return DType::kFloat32;
    case 64:
      return DType::kFloat64;
    default:
      return InvalidArgumentError(
          "UNSUPPORTED NBITS (= " + std::to_string(nbits) +
          ") IN SIGPROC HDR. ABORT.");
  }
}

StatusOr<PayloadLayout> PlanFilterbank(const Header& header,
                                       std::uint64_t payload_bytes) {
  PayloadLayout layout;
  PRIWO_ASSIGN_OR_RETURN(layout.dtype, SampleDType(header));
  PRIWO_ASSIGN_OR_RETURN(layout.nbits, GetNbits(header));
  PRIWO_ASSIGN_OR_RETURN(layout.nchans, GetCount(header, "nchans", {}));
  PRIWO_ASSIGN_OR_RETURN(layout.nifs, GetCount(header, "nifs", 1));
  const auto nbits = static_cast<std::uint64_t>(layout.nbits);
  if (layout.nchans >
      std::numeric_limits<std::uint64_t>::max() / nbits / layout.nifs) {
    return InvalidArgumentError(
        "NCHANS x NIFS TOO LARGE IN SIGPROC HDR. ABORT.");
  }
  const std::uint64_t bits_per_sample = nbits * layout.nchans * layout.nifs;
  if (payload_bytes * 8 % bits_per_sample != 0) {
    return DataLossError("TRUNCATED FILTERBANK DATA. ABORT.");
  }
  layout.nsamples =
      static_cast<std::size_t>(payload_bytes * 8 / bits_per_sample);
  return layout;
}

StatusOr<PayloadLayout> PlanTimeSeries(const Header& header,
                                       std::uint64_t payload_bytes) {
  PayloadLayout layout;
  PRIWO_ASSIGN_OR_RETURN(layout.dtype, SampleDType(header));
  PRIWO_ASSIGN_OR_RETURN(layout.nbits, GetNbits(header));
  const auto nbits = static_cast<std::uint64_t>(layout.nbits);
  if (payload_bytes * 8 % nbits != 0) {
    return DataLossError("TRUNCATED TIME SERIES DATA. ABORT.");
  }
  layout.nsamples = static_cast<std::size_t>(payload_bytes * 8 / nbits);
  return layout;
}

Status ReadPayload(InputFile& file, const Header& header,
                   const PayloadLayout& layout, std::span<std::byte> out) {
  if (out.size() != layout.NumBytes()) {
    return InvalidArgumentError("WRONG BUFFER SIZE FOR SIGPROC DATA. ABORT.");
  }
  if (!IsPacked(layout.nbits)) {
    return ReadElements(file, layout.dtype, header.endian, out, "SIGPROC DATA");
  }
  std::vector<std::uint8_t> packed(
      bits::PackedSize(layout.NumElements(), layout.nbits));
  PRIWO_RETURN_IF_ERROR(
      file.ReadExact(packed.data(), packed.size(), "SIGPROC DATA"));
  // Not in parallel: libgomp's threads do not survive a fork, so a read in a
  // multiprocessing worker would hang.
  return bits::Unpack(
      packed,
      std::span<std::uint8_t>(reinterpret_cast<std::uint8_t*>(out.data()),
                              out.size()),
      layout.nbits, bits::BitOrder::kLittle, /*parallel=*/false);
}

Status WriteFilterbank(const std::filesystem::path& path, const Header& header,
                       const ArrayView& data) {
  PRIWO_ASSIGN_OR_RETURN(const std::size_t nifs, GetCount(header, "nifs", 1));
  if (data.NumElements() == 0) {
    return InvalidArgumentError("NO DATA TO WRITE. ABORT.");
  }
  if (data.ndim() != (nifs > 1 ? 3U : 2U) ||
      (nifs > 1 && data.shape[0] != nifs)) {
    return InvalidArgumentError("DATA OF WRONG SHAPE. ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(const std::size_t nchans,
                         GetCount(header, "nchans", {}));
  const std::size_t nf = data.shape[data.ndim() - 2];
  if (nf != nchans) {
    return InvalidArgumentError("DATA WITH WRONG NUMBER OF CHANNELS (= " +
                                std::to_string(nf) + "). ABORT.");
  }
  PRIWO_RETURN_IF_ERROR(CheckData(header, data));
  // File order: sample, IF, channel.
  static constexpr std::array<std::size_t, 2> kAxes2 = {1, 0};
  static constexpr std::array<std::size_t, 3> kAxes3 = {2, 0, 1};
  if (nifs > 1) return WritePayload(path, header, data, kAxes3);
  return WritePayload(path, header, data, kAxes2);
}

Status WriteTimeSeries(const std::filesystem::path& path, const Header& header,
                       const ArrayView& data) {
  if (data.NumElements() == 0) {
    return InvalidArgumentError("NO DATA TO WRITE. ABORT.");
  }
  if (data.ndim() != 1) {
    return InvalidArgumentError("DATA OF WRONG SHAPE. ABORT.");
  }
  if (const auto nf = header.GetInt("nchans"); nf.has_value() && *nf != 1) {
    return InvalidArgumentError("METADATA HAS WRONG NUMBER OF CHANNELS (= " +
                                std::to_string(*nf) + "). ABORT.");
  }
  PRIWO_RETURN_IF_ERROR(CheckData(header, data));
  static constexpr std::array<std::size_t, 1> kAxes = {0};
  return WritePayload(path, header, data, kAxes);
}

}  // namespace priwo::sigproc
