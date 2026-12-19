// Copyright 2026 The priwo Authors
//
// Python bindings for SIGPROC headers, filterbank and time series files.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/string.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "bindings/bindings.hpp"
#include "bindings/convert.hpp"
#include "priwo/base/endian.hpp"
#include "priwo/base/file.hpp"
#include "priwo/sigproc/data.hpp"
#include "priwo/sigproc/header.hpp"

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

using sigproc::FieldType;
using sigproc::Header;

nb::dict HeaderToDict(const Header& header) {
  nb::dict meta;
  for (const sigproc::Field& field : header.fields) {
    std::visit(
        [&](const auto& value) {
          using T = std::decay_t<decltype(value)>;
          if constexpr (std::is_same_v<T, std::string>) {
            meta[field.key.c_str()] = nb::str(value.data(), value.size());
          } else if constexpr (std::is_same_v<T, double>) {
            meta[field.key.c_str()] = value;
          } else {
            meta[field.key.c_str()] = static_cast<std::int64_t>(value);
          }
        },
        field.value);
  }
  meta["endian"] = std::string(EndianName(header.endian));
  meta["size"] = header.size;
  const sigproc::DerivedPosition position = sigproc::DerivePosition(header);
  if (position.decdms && position.decrad && position.decdeg) {
    meta["decdms"] = *position.decdms;
    meta["decrad"] = *position.decrad;
    meta["decdeg"] = *position.decdeg;
  }
  if (position.rahms && position.rarad && position.radeg) {
    meta["rahms"] = *position.rahms;
    meta["rarad"] = *position.rarad;
    meta["radeg"] = *position.radeg;
  }
  return meta;
}

[[noreturn]] void WrongType(const std::string& key) {
  ThrowTypeError("WRONG TYPE FOR KEY \"" + key + "\" IN SIGPROC HDR. ABORT.");
}

std::int64_t ToInteger(nb::handle value, const std::string& key,
                       std::int64_t low, std::int64_t high) {
  // bool is an int in Python; floats are rejected.
  if (nb::isinstance<nb::float_>(value)) WrongType(key);
  std::int64_t integer = 0;
  if (!nb::try_cast(value, integer)) WrongType(key);
  if (integer < low || integer > high) {
    ThrowValueError("VALUE OF KEY \"" + key +
                    "\" OUT OF RANGE IN SIGPROC HDR. ABORT.");
  }
  return integer;
}

Header DictToHeader(const nb::dict& meta) {
  Header header;
  header.endian =
      ValueOrThrow(ParseEndian(GetString(meta, "endian", "little")));
  for (auto [key_handle, value] : meta) {
    if (!nb::isinstance<nb::str>(key_handle)) {
      ThrowTypeError("SIGPROC HDR KEYS MUST BE STRINGS. ABORT.");
    }
    auto key = nb::cast<std::string>(key_handle);
    if (sigproc::IsDerivedKey(key)) continue;
    const std::optional<FieldType> type = sigproc::LookupKey(key);
    if (!type.has_value()) {
      ThrowValueError("INVALID KEY \"" + key + "\" FOR SIGPROC HDR. ABORT.");
    }
    sigproc::Field field{key, 0};
    switch (*type) {
      case FieldType::kInt32:
        field.value = static_cast<std::int32_t>(
            ToInteger(value, key, std::numeric_limits<std::int32_t>::min(),
                      std::numeric_limits<std::int32_t>::max()));
        break;
      case FieldType::kInt8:
        field.value = static_cast<std::int8_t>(
            ToInteger(value, key, std::numeric_limits<std::int8_t>::min(),
                      std::numeric_limits<std::int8_t>::max()));
        break;
      case FieldType::kDouble: {
        double number = 0.0;
        if (nb::isinstance<nb::str>(value) || !nb::try_cast(value, number)) {
          WrongType(key);
        }
        field.value = number;
        break;
      }
      case FieldType::kString:
        if (!nb::isinstance<nb::str>(value)) WrongType(key);
        field.value = nb::cast<std::string>(value);
        break;
    }
    header.fields.push_back(std::move(field));
  }
  return header;
}

nb::dict ReadHdr(const std::filesystem::path& path) {
  InputFile file = ValueOrThrow(InputFile::Open(path));
  return HeaderToDict(ValueOrThrow(sigproc::ReadHeader(file)));
}

void WriteHdr(const nb::dict& meta, const std::filesystem::path& path) {
  const std::string bytes =
      ValueOrThrow(sigproc::SerializeHeader(DictToHeader(meta)));
  ThrowIfError(WriteWholeFile(path, bytes));
}

nb::tuple ReadFil(const std::filesystem::path& path) {
  InputFile file = ValueOrThrow(InputFile::Open(path));
  const Header header = ValueOrThrow(sigproc::ReadHeader(file));
  const sigproc::PayloadLayout layout =
      ValueOrThrow(sigproc::PlanFilterbank(header, file.Remaining()));
  OwnedBuffer buffer(layout.NumBytes());
  ThrowIfError(sigproc::ReadPayload(file, header, layout, buffer.bytes()));
  // The buffer is sample-major; return a (nchans, nsamples) or
  // (nifs, nchans, nsamples) view of it without copying.
  const auto nchans = static_cast<std::int64_t>(layout.nchans);
  const auto nifs = static_cast<std::int64_t>(layout.nifs);
  std::vector<std::size_t> shape;
  std::vector<std::int64_t> strides;
  if (layout.nifs > 1) {
    shape = {layout.nifs, layout.nchans, layout.nsamples};
    strides = {nchans, 1, nifs * nchans};
  } else {
    shape = {layout.nchans, layout.nsamples};
    strides = {1, nchans};
  }
  OutputArray data = std::move(buffer).Release(layout.dtype, std::move(shape),
                                               std::move(strides));
  return nb::make_tuple(HeaderToDict(header), data);
}

nb::tuple ReadTim(const std::filesystem::path& path) {
  InputFile file = ValueOrThrow(InputFile::Open(path));
  const Header header = ValueOrThrow(sigproc::ReadHeader(file));
  const sigproc::PayloadLayout layout =
      ValueOrThrow(sigproc::PlanTimeSeries(header, file.Remaining()));
  OwnedBuffer buffer(layout.NumBytes());
  ThrowIfError(sigproc::ReadPayload(file, header, layout, buffer.bytes()));
  OutputArray data =
      std::move(buffer).Release(layout.dtype, {layout.nsamples}, {1});
  return nb::make_tuple(HeaderToDict(header), data);
}

void WriteFil(const nb::dict& meta, const InputArray& data,
              const std::filesystem::path& path) {
  const Header header = DictToHeader(meta);
  ThrowIfError(sigproc::WriteFilterbank(path, header, ToArrayView(data)));
}

void WriteTim(const nb::dict& meta, const InputArray& data,
              const std::filesystem::path& path) {
  const Header header = DictToHeader(meta);
  ThrowIfError(sigproc::WriteTimeSeries(path, header, ToArrayView(data)));
}

}  // namespace

void BindSigproc(nb::module_& m) {
  m.def("readhdr", &ReadHdr, nb::arg("path"));
  m.def("writehdr", &WriteHdr, nb::arg("meta"), nb::arg("path"));
  m.def("readfil", &ReadFil, nb::arg("path"));
  m.def("writefil", &WriteFil, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"));
  m.def("readtim", &ReadTim, nb::arg("path"));
  m.def("writetim", &WriteTim, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"));
}

}  // namespace priwo::bindings
