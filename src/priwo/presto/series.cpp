// Copyright 2026 The priwo Authors

#include "priwo/presto/series.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <variant>

#include "priwo/base/endian.hpp"

namespace priwo::presto {
namespace {

const char* KindName(SeriesKind kind) {
  return kind == SeriesKind::kDat ? "DAT" : "FFT";
}

}  // namespace

DType SeriesDType(SeriesKind kind) {
  return kind == SeriesKind::kDat ? DType::kFloat32 : DType::kComplex64;
}

StatusOr<std::size_t> ExpectedElements(const Inf& inf, SeriesKind kind) {
  const InfValue* value = inf.Find("nsamples");
  if (value == nullptr) {
    return InvalidArgumentError("INF FILE HAS NO 'nsamples'. ABORT.");
  }
  std::int64_t nsamples = 0;
  if (const auto* integer = std::get_if<std::int64_t>(value)) {
    nsamples = *integer;
  } else if (const auto* real = std::get_if<double>(value)) {
    nsamples = static_cast<std::int64_t>(*real);
  } else {
    return TypeMismatchError("WRONG TYPE FOR KEY 'nsamples'. ABORT.");
  }
  if (nsamples < 0) {
    return InvalidArgumentError("NEGATIVE 'nsamples' IN INF FILE. ABORT.");
  }
  const auto count = static_cast<std::size_t>(nsamples);
  return kind == SeriesKind::kDat ? count : count / 2;
}

StatusOr<std::size_t> PlanSeriesRead(const Inf& inf, SeriesKind kind,
                                     std::uint64_t nbytes) {
  const std::size_t item = ItemSize(SeriesDType(kind));
  if (nbytes % item != 0) {
    return DataLossError(std::string("TRUNCATED ") + KindName(kind) +
                         " FILE. ABORT.");
  }
  const auto count = static_cast<std::size_t>(nbytes / item);
  PRIWO_ASSIGN_OR_RETURN(const std::size_t expected,
                         ExpectedElements(inf, kind));
  if (count != expected) {
    return InvalidArgumentError(std::string(KindName(kind)) + " FILE HAS " +
                                std::to_string(count) +
                                " VALUES, BUT ITS INF FILE IMPLIES " +
                                std::to_string(expected) + ". ABORT.");
  }
  return count;
}

Status ReadSeriesData(InputFile& file, SeriesKind kind,
                      std::span<std::byte> out) {
  return ReadElements(file, SeriesDType(kind), Endian::kLittle, out,
                      std::string(KindName(kind)) + " FILE");
}

Status WriteSeries(const std::filesystem::path& path, const Inf& inf,
                   SeriesKind kind, const ArrayView& data) {
  if (data.ndim() != 1) {
    return InvalidArgumentError("DATA OF WRONG SHAPE. ABORT.");
  }
  if (data.dtype != SeriesDType(kind)) {
    return TypeMismatchError("DATA OF WRONG TYPE. ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(const std::size_t expected,
                         ExpectedElements(inf, kind));
  if (data.NumElements() != expected) {
    return InvalidArgumentError("DATA HAS " +
                                std::to_string(data.NumElements()) +
                                " VALUES, BUT 'nsamples' IMPLIES " +
                                std::to_string(expected) + ". ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatInf(inf));
  PRIWO_ASSIGN_OR_RETURN(AtomicOutputFile file, AtomicOutputFile::Create(path));
  static constexpr std::array<std::size_t, 1> kAxes = {0};
  PRIWO_RETURN_IF_ERROR(WriteElements(data, kAxes, Endian::kLittle, file));
  PRIWO_ASSIGN_OR_RETURN(AtomicOutputFile inf_file,
                         AtomicOutputFile::Create(InfPathFor(path)));
  PRIWO_RETURN_IF_ERROR(inf_file.Write(text));
  // Close both before either is replaced, so that a full disk changes neither.
  PRIWO_RETURN_IF_ERROR(file.Close());
  PRIWO_RETURN_IF_ERROR(inf_file.Close());
  PRIWO_RETURN_IF_ERROR(file.Commit());
  return inf_file.Commit();
}

}  // namespace priwo::presto
