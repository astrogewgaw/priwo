// Copyright 2026 The priwo Authors
//
// Python bindings for telescope raw-data formats: GMRT, GUPPI and SPOTLIGHT.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/string.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/base/record.hpp"
#include "priwo/bindings/bindings.hpp"
#include "priwo/bindings/convert.hpp"
#include "priwo/gmrt/header.hpp"
#include "priwo/gmrt/raw.hpp"
#include "priwo/guppi/raw.hpp"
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
  ThrowIfError(gmrt::ReadRaw(file, layout, buffer.bytes()));
  // Time-major in the file; return a (nchans, nsamples) view.
  OutputArray data =
      std::move(buffer).Release(layout.dtype, {layout.nchans, layout.nsamples},
                                {1, static_cast<std::int64_t>(layout.nchans)});
  return nb::make_tuple(RecordToDict(header), data);
}

void WriteGmrtRaw(nb::handle /*meta*/, nb::handle /*data*/,
                  const std::filesystem::path& path, gmrt::HeaderKind kind) {
  ThrowIfError(gmrt::WriteRaw(path, Record(), ArrayView(), kind));
}

nb::list ReadGuppi(const std::filesystem::path& path) {
  const std::vector<guppi::Block> blocks = ValueOrThrow(guppi::ReadGuppi(path));
  nb::list out;
  for (const guppi::Block& block : blocks) {
    OwnedBuffer buffer(block.data.size() * sizeof(float));
    if (!block.data.empty()) {
      std::memcpy(buffer.bytes().data(), block.data.data(),
                  block.data.size() * sizeof(float));
    }
    OutputArray data = std::move(buffer).Release(
        DType::kComplex64, {block.nchans, block.nsamples, 2},
        {static_cast<std::int64_t>(block.nsamples * 2), 2, 1});
    out.append(nb::make_tuple(RecordToDict(block.header), data));
  }
  return out;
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
    derived fl, fh, bw and istdatetime.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is invalid or a required field is missing.
    OSError: If the file cannot be read.)");
  m.def(
      "writegmrthdr",
      [](nb::handle /*meta*/, const std::filesystem::path& path) {
        ThrowIfError(gmrt::WriteHeader(path, Record()));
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
    The header fields, with f0, df and fl/fh/bw in MHz, dt in seconds, and
    the derived istdatetime.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is invalid or a required field is missing.
    OSError: If the file cannot be read.)");
  m.def(
      "writegmrtahdr",
      [](nb::handle /*meta*/, const std::filesystem::path& path) {
        ThrowIfError(gmrt::WriteAsciiHeader(path, Record()));
      },
      nb::arg("meta"), nb::arg("path"),
      R"(Writes a GMRT ASCII header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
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
  m.def(
      "writegmrt",
      [](nb::handle meta, nb::handle data, const std::filesystem::path& path) {
        WriteGmrtRaw(meta, data, path, gmrt::HeaderKind::kHdr);
      },
      nb::arg("meta"), nb::arg("data"), nb::arg("path"),
      R"(Writes GMRT raw data and its header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
  m.def(
      "writegmrt2",
      [](nb::handle meta, nb::handle data, const std::filesystem::path& path) {
        WriteGmrtRaw(meta, data, path, gmrt::HeaderKind::kAhdr);
      },
      nb::arg("meta"), nb::arg("data"), nb::arg("path"),
      R"(Writes GMRT raw data and its ASCII header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
}

void BindGuppi(nb::module_& m) {
  m.def("readguppi", &ReadGuppi, nb::arg("path"),
        R"(Reads a GUPPI raw voltage file.

Args:
    path: Path to the file.

Returns:
    One (header, data) pair per block. data is complex64 with shape
    (nchans, nsamples, 2): one complex value per polarisation.

Raises:
    TypeError: If path is not a path.
    ValueError: If a header card is invalid, or the data is not 8-bit with
        4 polarisation values.
    OSError: If the file cannot be read.)");
  m.def(
      "writeguppi",
      [](nb::handle /*guppi*/, const std::filesystem::path& path) {
        ThrowIfError(guppi::WriteGuppi(path, {}));
      },
      nb::arg("guppi"), nb::arg("path"),
      R"(Writes a GUPPI raw file. Not supported yet.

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
    The header fields, the derived fl, fh, bw and istdatetime, and coords
    (ra, dec, bmidx and bmsubidx of the beam).

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is invalid or a required field is missing.
    OSError: If the file cannot be read.)");
  m.def(
      "writespotlighthdr",
      [](nb::handle /*meta*/, const std::filesystem::path& path) {
        ThrowIfError(spotlight::WriteHeader(path, Record()));
      },
      nb::arg("meta"), nb::arg("path"),
      R"(Writes a SPOTLIGHT header. Not supported yet.

Raises:
    NotImplementedError: Always.)");
  m.def(
      "readspotlight",
      [](const std::filesystem::path& path) {
        ThrowIfError(spotlight::ReadRaw(path));
      },
      nb::arg("path"),
      R"(Reads SPOTLIGHT raw data. Not supported yet.

Raises:
    NotImplementedError: Always.)");
  m.def(
      "writespotlight",
      [](nb::handle /*meta*/, nb::handle /*data*/,
         const std::filesystem::path& path) {
        ThrowIfError(spotlight::WriteRaw(path, Record(), ArrayView()));
      },
      nb::arg("meta"), nb::arg("data"), nb::arg("path"),
      R"(Writes SPOTLIGHT raw data. Not supported yet.

Raises:
    NotImplementedError: Always.)");
}

}  // namespace priwo::bindings
