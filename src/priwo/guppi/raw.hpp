// Copyright 2026 The priwo Authors
//
// GUPPI raw voltage files: blocks of FITS-like 80-character header cards
// ending with "END", each followed by BLOCSIZE bytes of 8-bit complex
// samples (padded to 512 bytes when DIRECTIO = 1).

#ifndef PRIWO_GUPPI_RAW_HPP_
#define PRIWO_GUPPI_RAW_HPP_

#include <cstddef>
#include <filesystem>
#include <vector>

#include "priwo/base/record.hpp"
#include "priwo/base/status.hpp"

namespace priwo::guppi {

struct Block {
  Record header;
  std::size_t nchans = 0;
  std::size_t nsamples = 0;
  std::size_t npol = 0;
  // (nchans, nsamples, 2) complex values, as interleaved float32 pairs:
  // polarisation 0 is re[0] + i im[2], polarisation 1 is re[1] + i im[3].
  std::vector<float> data;
};

StatusOr<std::vector<Block>> ReadGuppi(const std::filesystem::path& path);

// Not supported yet.
Status WriteGuppi(const std::filesystem::path& path,
                  const std::vector<Block>& blocks);

}  // namespace priwo::guppi

#endif  // PRIWO_GUPPI_RAW_HPP_
