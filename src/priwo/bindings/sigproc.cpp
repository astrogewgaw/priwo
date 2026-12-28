// Copyright 2026 The priwo Authors
//
// Python bindings for SIGPROC headers, filterbank and time series files.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/endian.hpp"
#include "priwo/base/file.hpp"
#include "priwo/bindings/bindings.hpp"
#include "priwo/bindings/convert.hpp"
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
          if constexpr (std::is_same_v<T, std::string> ||
                        std::is_same_v<T, double>) {
            meta[field.key.c_str()] = value;
          } else if constexpr (std::is_same_v<T, std::vector<double>>) {
            nb::list table;
            for (double frequency : value) table.append(frequency);
            meta[field.key.c_str()] = table;
          } else {
            meta[field.key.c_str()] = static_cast<std::int64_t>(value);
          }
        },
        field.value);
  }
  meta["endian"] = std::string(EndianName(header.endian));
  meta["size"] = header.size;
  if (const auto name = sigproc::TelescopeName(header)) {
    meta["telescope_name"] = *name;
  }
  if (const auto name = sigproc::MachineName(header)) {
    meta["machine_name"] = *name;
  }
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
      case FieldType::kInt64:
        field.value =
            ToInteger(value, key, std::numeric_limits<std::int64_t>::min(),
                      std::numeric_limits<std::int64_t>::max());
        break;
      case FieldType::kFrequencyTable: {
        std::vector<double> table;
        if (nb::isinstance<nb::str>(value)) WrongType(key);
        for (nb::handle item : nb::iter(value)) {
          double frequency = 0.0;
          if (nb::isinstance<nb::str>(item) || !nb::try_cast(item, frequency)) {
            WrongType(key);
          }
          table.push_back(frequency);
        }
        field.value = std::move(table);
        break;
      }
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
  ReadWithoutGil([&] {
    return sigproc::ReadPayload(file, header, layout, buffer.bytes());
  });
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
  ReadWithoutGil([&] {
    return sigproc::ReadPayload(file, header, layout, buffer.bytes());
  });
  OutputArray data =
      std::move(buffer).Release(layout.dtype, {layout.nsamples}, {1});
  return nb::make_tuple(HeaderToDict(header), data);
}

void WriteFil(const nb::dict& meta, nb::handle data,
              const std::filesystem::path& path) {
  const Header header = DictToHeader(meta);
  const InputArray array = ToInputArray(data, "DATA");
  ThrowIfError(sigproc::WriteFilterbank(path, header, ToArrayView(array)));
}

void WriteTim(const nb::dict& meta, nb::handle data,
              const std::filesystem::path& path) {
  const Header header = DictToHeader(meta);
  const InputArray array = ToInputArray(data, "DATA");
  ThrowIfError(sigproc::WriteTimeSeries(path, header, ToArrayView(array)));
}

}  // namespace

void BindSigproc(nb::module_& m) {
  m.def("readhdr", &ReadHdr, nb::arg("path"),
        R"(Reads a SIGPROC header.

Args:
    path: Path to a SIGPROC file (.fil, .tim, ...).

Returns:
    The header fields in file order (a FREQUENCY_START/FREQUENCY_END table
    comes back as the list "frequency_table"), followed by the derived keys
    endian, size (the header length in bytes), telescope_name and
    machine_name (when their IDs are present; "Unknown" for an ID without
    a known name) and, when the position is present, decdms/decrad/decdeg
    and rahms/rarad/radeg. Programs differ on two IDs, where SIGPROC's own
    names are used: telescope 9 is "140ft" (ATA in PRESTO), and machine 7
    is "GMRTFB" (SPIGOT in PRESTO).

Raises:
    TypeError: If path is not a path.
    ValueError: If the header is invalid, truncated or has an unknown key.
    OSError: If the file cannot be read.)");
  m.def("writehdr", &WriteHdr, nb::arg("meta"), nb::arg("path"),
        R"(Writes a file holding only a SIGPROC header.

Fields are written in the order of meta; derived keys are skipped. The
file is written atomically: on any error, nothing is left at path.

Args:
    meta: Header fields, as returned by readhdr.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or a value has the wrong type.
    ValueError: If meta has an unknown key or an invalid endian.
    OSError: If the file cannot be written.)");
  m.def("readfil", &ReadFil, nb::arg("path"),
        R"(Reads a SIGPROC filterbank file.

Args:
    path: Path to the file.

Returns:
    The header (see readhdr) and the data, in native byte order, with
    shape (nchans, nsamples), or (nifs, nchans, nsamples) when nifs > 1.
    1-, 2- and 4-bit data is unpacked to uint8.

Raises:
    TypeError: If path is not a path.
    ValueError: If the header is invalid or the data is truncated.
    OSError: If the file cannot be read.)");
  m.def("writefil", &WriteFil, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"),
        R"(Writes a SIGPROC filterbank file.

The data is converted to meta["endian"] and packed for 1-, 2- and 4-bit
files. The file is written atomically: on any error, nothing is left at
path.

Args:
    meta: Header fields, as returned by readfil.
    data: Array of shape (nchans, nsamples), or (nifs, nchans, nsamples)
        when nifs > 1, with the dtype that nbits and signed imply.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or data has the wrong dtype.
    ValueError: If data is empty, has the wrong shape or number of
        channels, or holds values that do not fit in nbits.
    OSError: If the file cannot be written.)");
  m.def("readtim", &ReadTim, nb::arg("path"),
        R"(Reads a SIGPROC time series file.

Args:
    path: Path to the file.

Returns:
    The header (see readhdr) and the 1-D data, in native byte order.

Raises:
    TypeError: If path is not a path.
    ValueError: If the header is invalid or the data is truncated.
    OSError: If the file cannot be read.)");
  m.def("writetim", &WriteTim, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"),
        R"(Writes a SIGPROC time series file.

The file is written atomically: on any error, nothing is left at path.

Args:
    meta: Header fields, as returned by readtim.
    data: 1-D array with the dtype that nbits and signed imply.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or data has the wrong dtype.
    ValueError: If data is empty or not 1-D, meta["nchans"] is not 1, or
        a value does not fit in nbits.
    OSError: If the file cannot be written.)");
}

}  // namespace priwo::bindings
