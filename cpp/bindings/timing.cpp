// Copyright 2026 The priwo Authors
//
// Python bindings for TEMPO/TEMPO2 files: polycos, TOAs and residuals.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "bindings/bindings.hpp"
#include "bindings/convert.hpp"
#include "priwo/base/endian.hpp"
#include "priwo/base/text.hpp"
#include "priwo/timing/polycos.hpp"
#include "priwo/timing/residuals.hpp"
#include "priwo/timing/toas.hpp"

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

using DoubleArray = nb::ndarray<const double, nb::c_contig, nb::device::cpu>;

constexpr double kDopplerUnit = 1e-4;
constexpr double kMicro = 1e-6;

OutputArray NewDoubleArray(const std::vector<double>& values) {
  OwnedBuffer buffer(values.size() * sizeof(double));
  if (!values.empty()) {
    std::memcpy(buffer.bytes().data(), values.data(),
                values.size() * sizeof(double));
  }
  return std::move(buffer).Release(DType::kFloat64, {values.size()}, {1});
}

nb::object OrNone(const std::optional<double>& value) {
  if (!value.has_value()) return nb::none();
  return nb::float_(*value);
}

std::optional<double> OptionalDouble(const nb::dict& meta, const char* key) {
  if (!meta.contains(key) || meta[key].is_none()) return std::nullopt;
  return RequireDouble(meta, key);
}

bool AllDigits(const std::string& text) {
  if (text.empty()) return false;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
  }
  return true;
}

// --- polycos -----------------------------------------------------------------

nb::list ReadPolycos(const std::filesystem::path& path) {
  const std::vector<timing::Polyco> polycos =
      ValueOrThrow(timing::ReadPolycos(path));
  nb::list out;
  for (const timing::Polyco& polyco : polycos) {
    nb::dict meta;
    meta["psr"] = polyco.psr;
    meta["date"] = polyco.date;
    meta["utc"] = polyco.utc;
    meta["tmidi"] = polyco.tmid.day;
    meta["tmidf"] = polyco.tmid.frac;
    meta["tmid"] = static_cast<double>(polyco.tmid.day) + polyco.tmid.frac;
    meta["dm"] = polyco.dm;
    meta["doppler"] =
        polyco.doppler ? nb::object(nb::float_(*polyco.doppler * kDopplerUnit))
                       : nb::none();
    meta["log10rms"] = OrNone(polyco.log10rms);
    meta["refphz"] = polyco.refphz;
    meta["f0"] = polyco.f0;
    if (AllDigits(polyco.obs)) {
      meta["obs"] = std::stoll(polyco.obs);
    } else {
      meta["obs"] = polyco.obs;
    }
    meta["dataspan"] = polyco.dataspan;
    meta["ncoeff"] = polyco.ncoeff;
    meta["obsfreq"] = polyco.obsfreq;
    meta["binphz"] = OrNone(polyco.binphz);
    out.append(nb::make_tuple(meta, NewDoubleArray(polyco.coeffs)));
  }
  return out;
}

void WritePolycos(const nb::list& polycos, const std::filesystem::path& path) {
  std::vector<timing::Polyco> out;
  for (nb::handle item : polycos) {
    if (!nb::isinstance<nb::tuple>(item) || nb::len(item) != 2) {
      ThrowTypeError("EACH POLYCO MUST BE A (META, COEFFS) TUPLE. ABORT.");
    }
    if (!nb::isinstance<nb::dict>(item[0])) {
      ThrowTypeError("POLYCO METADATA MUST BE A DICT. ABORT.");
    }
    const auto meta = nb::borrow<nb::dict>(item[0]);
    DoubleArray coeffs;
    if (!nb::try_cast(item[1], coeffs, /*convert=*/false)) {
      ThrowTypeError("POLYCO COEFFICIENTS MUST BE A FLOAT64 ARRAY. ABORT.");
    }
    timing::Polyco polyco;
    polyco.psr = RequireString(meta, "psr");
    polyco.date = RequireString(meta, "date");
    polyco.utc = RequireString(meta, "utc");
    if (meta.contains("tmidi") && meta.contains("tmidf")) {
      polyco.tmid =
          Mjd{RequireInt(meta, "tmidi"), RequireDouble(meta, "tmidf")};
    } else {
      const double tmid = RequireDouble(meta, "tmid");
      const double day = std::floor(tmid);
      polyco.tmid = Mjd{static_cast<std::int64_t>(day), tmid - day};
    }
    polyco.dm = RequireDouble(meta, "dm");
    if (const auto doppler = OptionalDouble(meta, "doppler")) {
      polyco.doppler = *doppler / kDopplerUnit;
    }
    polyco.log10rms = OptionalDouble(meta, "log10rms");
    polyco.refphz = RequireDouble(meta, "refphz");
    polyco.f0 = RequireDouble(meta, "f0");
    polyco.obs = nb::cast<std::string>(nb::str(Require(meta, "obs")));
    polyco.dataspan = RequireInt(meta, "dataspan");
    polyco.ncoeff = RequireInt(meta, "ncoeff");
    polyco.obsfreq = RequireDouble(meta, "obsfreq");
    polyco.binphz = OptionalDouble(meta, "binphz");
    polyco.coeffs.assign(coeffs.data(), coeffs.data() + coeffs.size());
    out.push_back(std::move(polyco));
  }
  ThrowIfError(timing::WritePolycos(path, out));
}

// --- TOAs --------------------------------------------------------------------

std::optional<timing::ToaFormat> ToFormat(
    const std::optional<std::string>& name) {
  if (!name.has_value()) return std::nullopt;
  return ValueOrThrow(timing::ParseToaFormat(*name));
}

nb::list ReadToas(const std::filesystem::path& path,
                  const std::optional<std::string>& fmt) {
  const std::vector<timing::Toa> toas =
      ValueOrThrow(timing::ReadToas(path, ToFormat(fmt)));
  nb::list out;
  for (const timing::Toa& toa : toas) {
    nb::dict item;
    item["toamjdi"] = toa.mjd.day;
    item["toamjdf"] = toa.mjd.frac;
    item["toaerr"] = toa.error;
    item["freq"] = toa.freq;
    item["dm"] = toa.dm;
    item["obs"] = toa.obs;
    item["name"] = toa.name;
    nb::dict flags;
    for (const auto& [key, value] : toa.flags) flags[key.c_str()] = value;
    item["flags"] = flags;
    item["format"] = std::string(timing::ToaFormatName(toa.format));
    out.append(item);
  }
  return out;
}

void WriteToas(const nb::list& toas, const std::filesystem::path& path,
               const std::optional<std::string>& fmt) {
  std::vector<timing::Toa> out;
  for (nb::handle item : toas) {
    if (!nb::isinstance<nb::dict>(item)) {
      ThrowTypeError("EACH TOA MUST BE A DICT. ABORT.");
    }
    const auto meta = nb::borrow<nb::dict>(item);
    timing::Toa toa;
    toa.format = timing::ToaFormat::kTempo2;
    if (meta.contains("format")) {
      toa.format =
          ValueOrThrow(timing::ParseToaFormat(RequireString(meta, "format")));
    }
    toa.mjd = Mjd{RequireInt(meta, "toamjdi"), RequireDouble(meta, "toamjdf")};
    toa.error = RequireDouble(meta, "toaerr");
    toa.freq = RequireDouble(meta, "freq");
    toa.dm = OptionalDouble(meta, "dm").value_or(0.0);
    toa.obs = nb::cast<std::string>(nb::str(Require(meta, "obs")));
    toa.name = meta.contains("name") ? RequireString(meta, "name") : "";
    if (meta.contains("flags")) {
      const nb::dict flags = RequireDict(meta, "flags");
      for (auto [key, value] : flags) {
        toa.flags.emplace_back(nb::cast<std::string>(nb::str(key)),
                               nb::cast<std::string>(nb::str(value)));
      }
    }
    out.push_back(std::move(toa));
  }
  ThrowIfError(timing::WriteToas(path, out, ToFormat(fmt)));
}

// --- residuals ---------------------------------------------------------------

nb::dict ReadResiduals(const std::filesystem::path& path) {
  const timing::Residuals residuals = ValueOrThrow(timing::ReadResiduals(path));
  const std::size_t ntoas = residuals.NumToas();
  std::vector<std::vector<double>> columns(timing::kResidualColumns,
                                           std::vector<double>(ntoas));
  for (std::size_t i = 0; i < ntoas; ++i) {
    for (std::size_t j = 0; j < timing::kResidualColumns; ++j) {
      columns[j][i] = residuals.values[i * timing::kResidualColumns + j];
    }
  }
  auto any_nonzero = [](const std::vector<double>& values) {
    for (double value : values) {
      if (value != 0.0) return true;
    }
    return false;
  };
  // Prefit residuals in seconds: scale by the pulse period, taken from the
  // postfit residuals, which TEMPO stores in both phase and seconds.
  double period = std::numeric_limits<double>::quiet_NaN();
  for (std::size_t i = 0; i < ntoas; ++i) {
    if (columns[1][i] != 0.0) {
      period = columns[2][i] / columns[1][i];
      break;
    }
  }
  std::vector<double> uncertainty = columns[6];
  for (double& value : uncertainty) value *= kMicro;
  std::vector<double> prefittime = columns[7];
  for (double& value : prefittime) value *= period;

  nb::dict out;
  out["endian"] = std::string(EndianName(residuals.endian));
  out["ntoas"] = ntoas;
  out["barytoas"] = NewDoubleArray(columns[0]);
  out["postfitphz"] = NewDoubleArray(columns[1]);
  out["postfittime"] = NewDoubleArray(columns[2]);
  if (any_nonzero(columns[3])) out["orbitphz"] = NewDoubleArray(columns[3]);
  if (any_nonzero(columns[4])) out["baryfreq"] = NewDoubleArray(columns[4]);
  if (any_nonzero(columns[5])) out["weight"] = NewDoubleArray(columns[5]);
  out["uncertainty"] = NewDoubleArray(uncertainty);
  out["prefitphz"] = NewDoubleArray(columns[7]);
  if (any_nonzero(columns[8])) out["ddm"] = NewDoubleArray(columns[8]);
  out["prefittime"] = NewDoubleArray(prefittime);
  return out;
}

void WriteResiduals(const nb::dict& res, const std::filesystem::path& path) {
  static constexpr std::array<const char*, timing::kResidualColumns> kKeys = {
      "barytoas", "postfitphz",  "postfittime", "orbitphz", "baryfreq",
      "weight",   "uncertainty", "prefitphz",   "ddm"};
  static constexpr std::array<bool, timing::kResidualColumns> kOptional = {
      false, false, false, true, true, true, false, false, true};
  std::vector<DoubleArray> columns(timing::kResidualColumns);
  std::size_t ntoas = 0;
  bool first = true;
  for (std::size_t j = 0; j < timing::kResidualColumns; ++j) {
    if (!res.contains(kKeys[j])) {
      if (kOptional[j]) continue;
      ThrowValueError(std::string("MISSING KEY \"") + kKeys[j] + "\". ABORT.");
    }
    if (!nb::try_cast(res[kKeys[j]], columns[j], /*convert=*/false)) {
      ThrowTypeError(std::string("WRONG TYPE FOR KEY \"") + kKeys[j] +
                     "\". ABORT.");
    }
    if (first) {
      ntoas = columns[j].size();
      first = false;
    } else if (columns[j].size() != ntoas) {
      ThrowValueError(std::string("KEY \"") + kKeys[j] +
                      "\" HAS THE WRONG LENGTH. ABORT.");
    }
  }
  timing::Residuals residuals;
  residuals.endian =
      ValueOrThrow(ParseEndian(GetString(res, "endian", "little")));
  residuals.values.assign(ntoas * timing::kResidualColumns, 0.0);
  for (std::size_t j = 0; j < timing::kResidualColumns; ++j) {
    if (columns[j].size() != ntoas) continue;  // Optional and absent.
    const double scale = j == 6 ? 1.0 / kMicro : 1.0;
    for (std::size_t i = 0; i < ntoas; ++i) {
      residuals.values[i * timing::kResidualColumns + j] =
          columns[j].data()[i] * scale;
    }
  }
  ThrowIfError(timing::WriteResiduals(path, residuals));
}

}  // namespace

void BindTiming(nb::module_& m) {
  m.def("readpolycos", &ReadPolycos, nb::arg("path"));
  m.def("writepolycos", &WritePolycos, nb::arg("polycos"), nb::arg("path"));
  m.def("readtoas", &ReadToas, nb::arg("path"), nb::arg("fmt").none());
  m.def("writetoas", &WriteToas, nb::arg("toas"), nb::arg("path"),
        nb::arg("fmt").none());
  m.def("readresiduals", &ReadResiduals, nb::arg("path"));
  m.def("writeresiduals", &WriteResiduals, nb::arg("res"), nb::arg("path"));
}

}  // namespace priwo::bindings
