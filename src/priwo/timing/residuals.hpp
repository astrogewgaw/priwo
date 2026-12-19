// Copyright 2026 The priwo Authors
//
// TEMPO binary residuals (resid2.tmp). Each TOA is one Fortran unformatted
// record of nine float64 values (TEMPO src/fit.f): barycentric TOA (MJD),
// postfit residual (phase), postfit residual (s), orbital phase, barycentric
// frequency (MHz), weight, uncertainty (us), prefit residual (phase) and DM
// correction. Records are framed by 4- or 8-byte length markers (= 72).

#ifndef PRIWO_TIMING_RESIDUALS_HPP_
#define PRIWO_TIMING_RESIDUALS_HPP_

#include <array>
#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

#include "priwo/base/endian.hpp"
#include "priwo/base/status.hpp"

namespace priwo::timing {

inline constexpr std::size_t kResidualColumns = 9;

struct Residuals {
  Endian endian = Endian::kLittle;
  std::size_t marker_size = 4;  // Bytes per record marker: 4 or 8.
  // Row-major (ntoas, 9) values, in native order.
  std::vector<double> values;

  std::size_t NumToas() const { return values.size() / kResidualColumns; }
};

StatusOr<Residuals> ReadResiduals(const std::filesystem::path& path);
Status WriteResiduals(const std::filesystem::path& path,
                      const Residuals& residuals);

}  // namespace priwo::timing

#endif  // PRIWO_TIMING_RESIDUALS_HPP_
