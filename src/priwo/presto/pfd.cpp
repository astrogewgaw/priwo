// Copyright 2026 The priwo Authors

#include "priwo/presto/pfd.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "priwo/base/array.hpp"

namespace priwo::presto {
namespace {

constexpr std::size_t kPositionLength = 16;
constexpr std::size_t kNumStats = 7;
// Counts larger than this in the native reading mean the other byte order.
constexpr std::int64_t kMaxPlausibleCount = 100000;
constexpr std::int32_t kMaxStringLength = 65536;

class Reader {
 public:
  Reader(InputFile& file, Endian endian) : file_(file), endian_(endian) {}

  template <typename T>
  Status Scalar(T& value) {
    PRIWO_RETURN_IF_ERROR(file_.ReadExact(&value, sizeof(value), "PFD FILE"));
    value = ToFromEndian(value, endian_);
    return OkStatus();
  }

  Status String(std::string& text) {
    std::int32_t length = 0;
    PRIWO_RETURN_IF_ERROR(Scalar(length));
    if (length < 0 || length > kMaxStringLength) {
      return InvalidArgumentError("INVALID STRING LENGTH IN PFD FILE. ABORT.");
    }
    text.assign(static_cast<std::size_t>(length), '\0');
    return file_.ReadExact(text.data(), text.size(), "PFD FILE");
  }

  Status Periods(PfdPeriods& periods) {
    float power = 0.0F;
    PRIWO_RETURN_IF_ERROR(Scalar(power));
    PRIWO_RETURN_IF_ERROR(
        file_.ReadExact(periods.pad.data(), periods.pad.size(), "PFD FILE"));
    periods.power = power;
    PRIWO_RETURN_IF_ERROR(Scalar(periods.p));
    PRIWO_RETURN_IF_ERROR(Scalar(periods.pd));
    return Scalar(periods.pdd);
  }

 private:
  InputFile& file_;
  Endian endian_;
};

class Writer {
 public:
  explicit Writer(Endian endian) : endian_(endian) {}

  template <typename T>
  void Scalar(T value) {
    AppendScalar(out_, value, endian_);
  }

  void String(const std::string& text) {
    Scalar(static_cast<std::int32_t>(text.size()));
    out_.append(text);
  }

  void Bytes(const char* data, std::size_t size) { out_.append(data, size); }

  void Periods(const PfdPeriods& periods) {
    Scalar(static_cast<float>(periods.power));
    Bytes(periods.pad.data(), periods.pad.size());
    Scalar(periods.p);
    Scalar(periods.pd);
    Scalar(periods.pdd);
  }

  void Doubles(std::span<const double> values) {
    for (double value : values) Scalar(value);
  }

  const std::string& bytes() const { return out_; }

 private:
  Endian endian_;
  std::string out_;
};

Status CheckLength(std::span<const double> values, std::size_t expected,
                   const char* name) {
  if (values.size() == expected) return OkStatus();
  return InvalidArgumentError(
      std::string(name) + " HAS " + std::to_string(values.size()) +
      " VALUES, EXPECTED " + std::to_string(expected) + ". ABORT.");
}

constexpr std::string_view kUnknown = "Unknown";

// Whether `text` can be a PRESTO position string: digits, ':', '.', '-' and
// NUL only.
bool IsPositionText(std::string_view text) {
  for (char c : text) {
    if ((c < '0' || c > '9') && c != ':' && c != '.' && c != '-' && c != '\0') {
      return false;
    }
  }
  return true;
}

std::string_view RawText(const std::array<char, kPositionLength>& raw) {
  const std::string_view view(raw.data(), raw.size());
  return view.substr(0, view.find('\0'));
}

// The 16 bytes to write for `text`: the bytes it was read from, if
// unchanged.
std::array<char, kPositionLength> EncodePosition(
    const std::string& text, const std::array<char, kPositionLength>& raw) {
  if (RawText(raw) == text) return raw;
  std::array<char, kPositionLength> out{};
  std::ranges::copy(text, out.begin());
  return out;
}

Status CheckCount(std::int32_t value, const char* name) {
  if (value >= 0) return OkStatus();
  return InvalidArgumentError(std::string("NEGATIVE ") + name +
                              " IN PFD FILE. ABORT.");
}

}  // namespace

std::size_t PfdHeader::NumProfileValues() const {
  return static_cast<std::size_t>(npart) * static_cast<std::size_t>(nsub) *
         static_cast<std::size_t>(nbins);
}

std::size_t PfdHeader::NumStatValues() const {
  return static_cast<std::size_t>(npart) * static_cast<std::size_t>(nsub) *
         kNumStats;
}

StatusOr<PfdHeader> ReadPfdHeader(InputFile& file) {
  PfdHeader pfd;
  // Sniff the byte order from the first five counts, as PRESTO does.
  std::array<std::int32_t, 5> counts{};
  PRIWO_RETURN_IF_ERROR(
      file.ReadExact(counts.data(), sizeof(counts), "PFD FILE"));
  pfd.endian = Endian::kLittle;
  for (std::int32_t& count : counts) {
    count = ToFromEndian(count, Endian::kLittle);
    if (std::llabs(static_cast<std::int64_t>(count)) > kMaxPlausibleCount) {
      pfd.endian = Endian::kBig;
    }
  }
  if (pfd.endian == Endian::kBig) {
    for (std::int32_t& count : counts) count = ByteSwap(count);
  }
  pfd.ndms = counts[0];
  pfd.nperiods = counts[1];
  pfd.npdots = counts[2];
  pfd.nsub = counts[3];
  pfd.npart = counts[4];

  Reader in(file, pfd.endian);
  for (std::int32_t* value : {&pfd.nbins, &pfd.nchan, &pfd.pstep, &pfd.pdstep,
                              &pfd.dmstep, &pfd.ndmfact, &pfd.npfact}) {
    PRIWO_RETURN_IF_ERROR(in.Scalar(*value));
  }
  PRIWO_RETURN_IF_ERROR(CheckCount(pfd.ndms, "NDMS"));
  PRIWO_RETURN_IF_ERROR(CheckCount(pfd.nperiods, "NPERIODS"));
  PRIWO_RETURN_IF_ERROR(CheckCount(pfd.npdots, "NPDOTS"));
  PRIWO_RETURN_IF_ERROR(CheckCount(pfd.nsub, "NSUB"));
  PRIWO_RETURN_IF_ERROR(CheckCount(pfd.npart, "NPART"));
  PRIWO_RETURN_IF_ERROR(CheckCount(pfd.nbins, "NBINS"));
  for (std::string* text :
       {&pfd.filename, &pfd.candname, &pfd.telescope, &pfd.pgdev}) {
    PRIWO_RETURN_IF_ERROR(in.String(*text));
  }
  // Older files have no RA/DEC strings: there, these 16 bytes are already
  // dt and startT.
  std::array<char, kPositionLength> first{};
  PRIWO_RETURN_IF_ERROR(file.ReadExact(first.data(), first.size(), "PFD FILE"));
  if (IsPositionText(std::string_view(first.data(), first.size()))) {
    pfd.ra_raw = first;
    pfd.ra = std::string(RawText(first));
    PRIWO_RETURN_IF_ERROR(
        file.ReadExact(pfd.dec_raw.data(), pfd.dec_raw.size(), "PFD FILE"));
    pfd.dec = std::string(RawText(pfd.dec_raw));
    PRIWO_RETURN_IF_ERROR(in.Scalar(pfd.tsamp));
    PRIWO_RETURN_IF_ERROR(in.Scalar(pfd.start_t));
  } else {
    pfd.ra = std::string(kUnknown);
    pfd.dec = std::string(kUnknown);
    pfd.tsamp = LoadScalar<double>(
        reinterpret_cast<const std::byte*>(first.data()), pfd.endian);
    pfd.start_t = LoadScalar<double>(
        reinterpret_cast<const std::byte*>(first.data() + sizeof(double)),
        pfd.endian);
  }
  for (double* value : {&pfd.end_t, &pfd.tepoch, &pfd.bepoch, &pfd.avgvoverc,
                        &pfd.lofreq, &pfd.chanwid, &pfd.bestdm}) {
    PRIWO_RETURN_IF_ERROR(in.Scalar(*value));
  }
  PRIWO_RETURN_IF_ERROR(in.Periods(pfd.topo));
  PRIWO_RETURN_IF_ERROR(in.Periods(pfd.bary));
  PRIWO_RETURN_IF_ERROR(in.Periods(pfd.fold));
  PfdOrbit& orbit = pfd.orbital;
  for (double* value : {&orbit.p, &orbit.e, &orbit.x, &orbit.w, &orbit.t,
                        &orbit.pd, &orbit.wd}) {
    PRIWO_RETURN_IF_ERROR(in.Scalar(*value));
  }
  const std::uint64_t expected =
      8 * (static_cast<std::uint64_t>(pfd.ndms) + pfd.nperiods + pfd.npdots +
           pfd.NumProfileValues() + pfd.NumStatValues());
  if (file.Remaining() < expected) {
    return DataLossError("UNEXPECTED END OF PFD FILE. ABORT.");
  }
  if (file.Remaining() > expected) {
    return InvalidArgumentError(
        std::to_string(file.Remaining() - expected) +
        " UNEXPECTED BYTES AFTER THE PFD STATS. ABORT.");
  }
  return pfd;
}

Status ReadPfdArray(InputFile& file, Endian endian, std::span<double> out) {
  return ReadElements(file, DType::kFloat64, endian,
                      std::as_writable_bytes(out), "PFD FILE");
}

Status WritePfd(const std::filesystem::path& path, const PfdHeader& pfd,
                const PfdArrays& arrays) {
  // Validate everything before touching the file system.
  const bool has_position = !(pfd.ra == kUnknown && pfd.dec == kUnknown);
  if (has_position) {
    for (const std::string* position : {&pfd.ra, &pfd.dec}) {
      const std::string name = position == &pfd.ra ? "RA" : "DEC";
      if (position->size() > kPositionLength) {
        return InvalidArgumentError(name + " LONGER THAN 16 BYTES. ABORT.");
      }
      if (!IsPositionText(*position)) {
        return InvalidArgumentError(
            name + " MUST BE DIGITS, ':', '.' AND '-' ONLY. ABORT.");
      }
    }
  }
  for (std::int32_t count :
       {pfd.ndms, pfd.nperiods, pfd.npdots, pfd.nsub, pfd.npart, pfd.nbins}) {
    if (count < 0) return InvalidArgumentError("NEGATIVE COUNT. ABORT.");
  }
  PRIWO_RETURN_IF_ERROR(
      CheckLength(arrays.dms, static_cast<std::size_t>(pfd.ndms), "DMS"));
  PRIWO_RETURN_IF_ERROR(CheckLength(
      arrays.periods, static_cast<std::size_t>(pfd.nperiods), "PERIODS"));
  PRIWO_RETURN_IF_ERROR(
      CheckLength(arrays.pdots, static_cast<std::size_t>(pfd.npdots), "PDOTS"));
  PRIWO_RETURN_IF_ERROR(
      CheckLength(arrays.profs, pfd.NumProfileValues(), "PROFS"));
  PRIWO_RETURN_IF_ERROR(
      CheckLength(arrays.stats, pfd.NumStatValues(), "STATS"));

  Writer out(pfd.endian);
  for (std::int32_t value : {pfd.ndms, pfd.nperiods, pfd.npdots, pfd.nsub,
                             pfd.npart, pfd.nbins, pfd.nchan, pfd.pstep,
                             pfd.pdstep, pfd.dmstep, pfd.ndmfact, pfd.npfact}) {
    out.Scalar(value);
  }
  out.String(pfd.filename);
  out.String(pfd.candname);
  out.String(pfd.telescope);
  out.String(pfd.pgdev);
  if (has_position) {
    const auto ra = EncodePosition(pfd.ra, pfd.ra_raw);
    const auto dec = EncodePosition(pfd.dec, pfd.dec_raw);
    out.Bytes(ra.data(), ra.size());
    out.Bytes(dec.data(), dec.size());
  }
  for (double value :
       {pfd.tsamp, pfd.start_t, pfd.end_t, pfd.tepoch, pfd.bepoch,
        pfd.avgvoverc, pfd.lofreq, pfd.chanwid, pfd.bestdm}) {
    out.Scalar(value);
  }
  out.Periods(pfd.topo);
  out.Periods(pfd.bary);
  out.Periods(pfd.fold);
  const PfdOrbit& orbit = pfd.orbital;
  for (double value :
       {orbit.p, orbit.e, orbit.x, orbit.w, orbit.t, orbit.pd, orbit.wd}) {
    out.Scalar(value);
  }
  out.Doubles(arrays.dms);
  out.Doubles(arrays.periods);
  out.Doubles(arrays.pdots);
  out.Doubles(arrays.profs);
  out.Doubles(arrays.stats);
  return WriteWholeFile(path, out.bytes());
}

}  // namespace priwo::presto
