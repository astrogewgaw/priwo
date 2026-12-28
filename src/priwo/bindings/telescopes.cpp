// Copyright 2026 The priwo Authors
//
// Python bindings for telescope formats: GMRT raw data and headers, and
// SPOTLIGHT headers.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <utility>

#include "priwo/base/file.hpp"
#include "priwo/base/record.hpp"
#include "priwo/bindings/bindings.hpp"
#include "priwo/bindings/convert.hpp"
#include "priwo/gmrt/header.hpp"
#include "priwo/gmrt/raw.hpp"
#include "priwo/spotlight/header.hpp"

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

nb::tuple ReadGmrtRaw(const std::filesystem::path& path,
                      gmrt::HeaderKind kind) {
  const std::filesystem::path header_path = gmrt::HeaderPathFor(path, kind);
  const Record header = ValueOrThrow(kind == gmrt::HeaderKind::kHdr
                                         ? gmrt::ReadHeader(header_path)
                                         : gmrt::ReadAsciiHeader(header_path));
  InputFile file = ValueOrThrow(InputFile::Open(path));
  const gmrt::RawLayout layout =
      ValueOrThrow(gmrt::PlanRaw(header, file.Remaining()));
  OwnedBuffer buffer(layout.NumBytes());
  ReadWithoutGil([&] { return gmrt::ReadRaw(file, layout, buffer.bytes()); });
  // Time-major in the file; return a (nchans, nsamples) view.
  OutputArray data =
      std::move(buffer).Release(layout.dtype, {layout.nchans, layout.nsamples},
                                {1, static_cast<std::int64_t>(layout.nchans)});
  return nb::make_tuple(RecordToDict(header), data);
}

void WriteGmrtRaw(nb::handle /*meta*/, nb::handle /*data*/,
                  const std::filesystem::path& /*path*/) {
  ThrowIfError(
      UnimplementedError("WRITING GMRT RAW DATA IS NOT SUPPORTED. ABORT."));
}

}  // namespace

void BindGmrt(nb::module_& m) {
  m.def(
      "readgmrthdr",
      [](const std::filesystem::path& path) {
        return RecordToDict(ValueOrThrow(gmrt::ReadHeader(path)));
      },
      nb::arg("path"),
      R"(Reads the "key : value" header of GMRT raw data (*.raw.hdr).

Args:
    path: Path to the header.

Returns:
    The header fields, with ra/dec as "XhYmZs"/"XdYmZs" strings and the
    derived fl, fh, bw and istdatetime. f0, df, fl, fh and bw are in MHz.
    dt is in microseconds, unlike readgmrtahdr, which gives seconds. isttime
    holds the header's "UTC" field as it is, so istdatetime is in the time
    zone of that field.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is invalid or a required field is missing.
    OSError: If the file cannot be read.)");
  m.def(
      "writegmrthdr",
      [](nb::handle /*meta*/, const std::filesystem::path& /*path*/) {
        ThrowIfError(UnimplementedError(
            "WRITING GMRT HDR FILES IS NOT SUPPORTED. ABORT."));
      },
      nb::arg("meta"), nb::arg("path"),
      R"(Writes a GMRT raw-data header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
  m.def(
      "readgmrtahdr",
      [](const std::filesystem::path& path) {
        return RecordToDict(ValueOrThrow(gmrt::ReadAsciiHeader(path)));
      },
      nb::arg("path"),
      R"(Reads a GMRT "key = value" ASCII header (*.ahdr).

Args:
    path: Path to the header.

Returns:
    The header fields, with f0, df and bw in MHz and dt in seconds, and the
    derived fl and fh (the lowest and highest channel, in MHz) and
    istdatetime. Text keeps its trailing spaces, if any.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is invalid or a required field is missing.
    OSError: If the file cannot be read.)");
  m.def(
      "writegmrtahdr",
      [](const nb::dict& meta, const std::filesystem::path& path) {
        ThrowIfError(gmrt::WriteAsciiHeader(
            path, DictToRecord(meta, &gmrt::IsAsciiKeyWritten)));
      },
      nb::arg("meta"), nb::arg("path"),
      R"(Writes a GMRT "key = value" ASCII header (*.ahdr).

Args:
    meta: The header fields, with the keys and units of readgmrtahdr. f0,
        df, nf, dt, nbits, istdate and isttime are required; other fields
        are left out of the file if they are missing. Channel 0 is the
        highest if f0 equals fh or df is negative, else the lowest. Keys
        that the format does not have are ignored, and readgmrtahdr skips
        lines that it does not know, so those are lost on a round trip.
    path: Path to write to.

Raises:
    TypeError: If a value has the wrong type.
    ValueError: If a required field is missing or a value cannot be written.
    OSError: If the file cannot be written.)");
  m.def(
      "readgmrt",
      [](const std::filesystem::path& path) {
        return ReadGmrtRaw(path, gmrt::HeaderKind::kHdr);
      },
      nb::arg("path"),
      R"(Reads GMRT raw data, with its header "<path>.hdr".

Args:
    path: Path to the data.

Returns:
    The header (see readgmrthdr) and the data, shaped (nf, nt).

Raises:
    TypeError: If path is not a path.
    ValueError: If the header is invalid, nbits is not 8, 16, 32 or 64,
        or the data is truncated.
    OSError: If a file cannot be read.)");
  m.def(
      "readgmrt2",
      [](const std::filesystem::path& path) {
        return ReadGmrtRaw(path, gmrt::HeaderKind::kAhdr);
      },
      nb::arg("path"),
      R"(Reads GMRT raw data, with its ASCII header "<path>.ahdr".

Args:
    path: Path to the data.

Returns:
    The header (see readgmrtahdr) and the data, shaped (nf, nt).

Raises:
    TypeError: If path is not a path.
    ValueError: If the header is invalid, nbits is not 8, 16, 32 or 64,
        or the data is truncated.
    OSError: If a file cannot be read.)");
  m.def("writegmrt", &WriteGmrtRaw, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"),
        R"(Writes GMRT raw data and its header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
  m.def("writegmrt2", &WriteGmrtRaw, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"),
        R"(Writes GMRT raw data and its ASCII header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
}

void BindSpotlight(nb::module_& m) {
  m.def(
      "readspotlighthdr",
      [](const std::filesystem::path& path) {
        return RecordToDict(ValueOrThrow(spotlight::ReadHeader(path)));
      },
      nb::arg("path"),
      R"(Reads a SPOTLIGHT beam header.

Args:
    path: Path to the header.

Returns:
    The header fields, with f0, df and bw in MHz and dt in microseconds;
    the derived fl and fh (the lowest and highest channel, in MHz) and
    istdatetime; beams, a list with the ra, dec, bmidx and bmsubidx of
    every beam; and coords, the last of these. Text keeps its trailing
    spaces, if any.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is invalid or a required field is missing.
    OSError: If the file cannot be read.)");
  m.def(
      "writespotlighthdr",
      [](const nb::dict& meta, const std::filesystem::path& path) {
        ThrowIfError(spotlight::WriteHeader(
            path, DictToRecord(meta, &spotlight::IsWritten)));
      },
      nb::arg("meta"), nb::arg("path"),
      R"(Writes a SPOTLIGHT beam header.

Args:
    meta: The header fields, with the keys and units of readspotlighthdr.
        f0, df, nf, dt, nbits, nbeams, istdate and isttime are required;
        other fields are left out of the file if they are missing. Channel 0
        is the highest if f0 equals fh or df is negative, else the lowest.
        Without beams, the single beam in coords is written. Keys that the
        format does not have are ignored.
    path: Path to write to.

Raises:
    TypeError: If a value has the wrong type.
    ValueError: If a required field is missing or a value cannot be written.
    OSError: If the file cannot be written.)");
}

}  // namespace priwo::bindings
