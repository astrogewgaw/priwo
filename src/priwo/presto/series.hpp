// Copyright 2026 The priwo Authors
//
// PRESTO time series (*.dat, float32) and FFT (*.fft, complex64) files. The
// payload is raw little-endian samples; the metadata lives in the .inf file
// with the same stem. A .dat holds N samples and a .fft N / 2 complex
// amplitudes, where N is the .inf "nsamples".

#ifndef PRIWO_PRESTO_SERIES_HPP_
#define PRIWO_PRESTO_SERIES_HPP_

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

#include "priwo/base/array.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/status.hpp"
#include "priwo/presto/inf.hpp"

namespace priwo::presto {

enum class SeriesKind { kDat, kFft };

// The element type of each kind: float32 or complex64.
DType SeriesDType(SeriesKind kind);

// The number of elements the .inf file implies.
StatusOr<std::size_t> ExpectedElements(const Inf& inf, SeriesKind kind);

// Checks that a payload of `nbytes` bytes matches `inf`, and returns the
// number of elements in it.
StatusOr<std::size_t> PlanSeriesRead(const Inf& inf, SeriesKind kind,
                                     std::uint64_t nbytes);

// Reads `out.size()` bytes of samples into `out`, in native order.
Status ReadSeriesData(InputFile& file, SeriesKind kind,
                      std::span<std::byte> out);

// Writes the data file and its .inf sidecar. Both are validated before
// either is written, and each is written atomically.
Status WriteSeries(const std::filesystem::path& path, const Inf& inf,
                   SeriesKind kind, const ArrayView& data);

}  // namespace priwo::presto

#endif  // PRIWO_PRESTO_SERIES_HPP_
