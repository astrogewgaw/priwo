// Copyright 2026 The priwo Authors

#include "priwo/guppi/raw.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"
#include "priwo/base/text.hpp"

namespace priwo::guppi {
namespace {

constexpr std::size_t kCardLength = 80;
constexpr std::size_t kDirectIoAlignment = 512;

Status BadBlock(std::size_t offset) {
  return InvalidArgumentError("ERROR WHILE READING BLOCK AT BYTE " +
                              std::to_string(offset) + ". ABORT.");
}

// Converts a card value: quoted text, a float (contains '.' or 'e') or an
// integer.
StatusOr<RecordValue> CardValue(std::string_view value, std::size_t offset) {
  if (value.find('\'') != std::string_view::npos) {
    std::string_view text = value;
    while (!text.empty() && text.front() == '\'') text.remove_prefix(1);
    while (!text.empty() && text.back() == '\'') text.remove_suffix(1);
    return RecordValue(std::string(Trim(text)));
  }
  if (value.find('.') != std::string_view::npos ||
      value.find('e') != std::string_view::npos) {
    const StatusOr<double> number = ParseDouble(value, "card");
    if (!number.ok()) return BadBlock(offset);
    return RecordValue(*number);
  }
  const StatusOr<std::int64_t> number = ParseInt(value, "card");
  if (!number.ok()) return BadBlock(offset);
  return RecordValue(*number);
}

StatusOr<std::int64_t> GetInt(const Record& header, std::string_view key,
                              std::size_t offset) {
  if (const auto* value = header.Get<std::int64_t>(key)) return *value;
  if (const auto* text = header.Get<std::string>(key)) {
    const StatusOr<std::int64_t> number = ParseInt(*text, key);
    if (number.ok()) return *number;
  }
  if (const auto* real = header.Get<double>(key)) {
    return static_cast<std::int64_t>(*real);
  }
  (void)offset;
  return InvalidArgumentError("MISSING OR INVALID " + std::string(key) +
                              " IN GUPPI BLOCK. ABORT.");
}

}  // namespace

StatusOr<std::vector<Block>> ReadGuppi(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string bytes, ReadWholeFile(path));
  std::vector<Block> blocks;
  std::size_t position = 0;
  while (position + kCardLength <= bytes.size()) {
    const std::size_t start = position;
    Block block;
    while (true) {
      if (position + kCardLength > bytes.size()) {
        return DataLossError("UNEXPECTED END OF GUPPI HEADER. ABORT.");
      }
      const std::string_view card =
          Trim(std::string_view(bytes).substr(position, kCardLength));
      position += kCardLength;
      for (char c : card) {
        if (static_cast<unsigned char>(c) >= 0x80) {
          return InvalidArgumentError("FILE NOT VALID GUPPI FILE. ABORT.");
        }
      }
      if (card.starts_with("END")) break;
      const std::size_t equals = card.find('=');
      if (equals == std::string_view::npos ||
          card.find('=', equals + 1) != std::string_view::npos) {
        return BadBlock(start);
      }
      PRIWO_ASSIGN_OR_RETURN(RecordValue value,
                             CardValue(Trim(card.substr(equals + 1)), start));
      block.header.Set(Trim(card.substr(0, equals)), std::move(value));
    }
    const auto* directio = block.header.Find("DIRECTIO");
    if (directio != nullptr) {
      PRIWO_ASSIGN_OR_RETURN(const std::int64_t flag,
                             GetInt(block.header, "DIRECTIO", start));
      if (flag == 1 && position % kDirectIoAlignment != 0) {
        position += kDirectIoAlignment - position % kDirectIoAlignment;
      }
    }
    PRIWO_ASSIGN_OR_RETURN(const std::int64_t npol,
                           GetInt(block.header, "NPOL", start));
    PRIWO_ASSIGN_OR_RETURN(const std::int64_t nchans,
                           GetInt(block.header, "OBSNCHAN", start));
    PRIWO_ASSIGN_OR_RETURN(const std::int64_t nbits,
                           GetInt(block.header, "NBITS", start));
    PRIWO_ASSIGN_OR_RETURN(const std::int64_t blocsize,
                           GetInt(block.header, "BLOCSIZE", start));
    if (nbits != 8 || npol != 4 || nchans < 1 || blocsize < 0 ||
        blocsize % (nchans * npol) != 0) {
      return InvalidArgumentError(
          "ONLY 8-BIT, 4-POLARISATION GUPPI DATA IS SUPPORTED. ABORT.");
    }
    if (position + static_cast<std::size_t>(blocsize) > bytes.size()) {
      return DataLossError("TRUNCATED GUPPI DATA. ABORT.");
    }
    block.nchans = static_cast<std::size_t>(nchans);
    block.npol = static_cast<std::size_t>(npol);
    block.nsamples = static_cast<std::size_t>(blocsize / (nchans * npol));
    const auto* samples =
        reinterpret_cast<const std::int8_t*>(bytes.data() + position);
    const std::size_t nvalues = block.nchans * block.nsamples;
    block.data.resize(nvalues * 2 * 2);
    for (std::size_t i = 0; i < nvalues; ++i) {
      const std::int8_t* sample = samples + i * block.npol;
      for (std::size_t pol = 0; pol < 2; ++pol) {
        block.data[(i * 2 + pol) * 2] = sample[pol];
        block.data[(i * 2 + pol) * 2 + 1] = sample[pol + 2];
      }
    }
    position += static_cast<std::size_t>(blocsize);
    blocks.push_back(std::move(block));
  }
  return blocks;
}

Status WriteGuppi(const std::filesystem::path& /*path*/,
                  const std::vector<Block>& /*blocks*/) {
  return UnimplementedError("WRITING GUPPI FILES IS NOT SUPPORTED. ABORT.");
}

}  // namespace priwo::guppi
