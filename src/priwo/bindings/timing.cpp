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
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/endian.hpp"
#include "priwo/base/text.hpp"
#include "priwo/bindings/bindings.hpp"
#include "priwo/bindings/convert.hpp"
#include "priwo/timing/parfile.hpp"
#include "priwo/timing/polycos.hpp"
#include "priwo/timing/residuals.hpp"
#include "priwo/timing/toas.hpp"

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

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
    if ((!nb::isinstance<nb::tuple>(item) && !nb::isinstance<nb::list>(item)) ||
        nb::len(item) != 2) {
      ThrowTypeError("EACH POLYCO MUST BE A (META, COEFFS) TUPLE. ABORT.");
    }
    if (!nb::isinstance<nb::dict>(item[0])) {
      ThrowTypeError("POLYCO METADATA MUST BE A DICT. ABORT.");
    }
    const auto meta = nb::borrow<nb::dict>(item[0]);
    const DoubleArray coeffs = ToDoubleArray(item[1], "POLYCO COEFFICIENTS");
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

// Converts an uncertainty back to microseconds, choosing among the doubles
// nearest to seconds * 1e6 one that the reader maps back to exactly
// `seconds`, so that a file read and written back is identical.
double SecondsToMicroseconds(double seconds) {
  const double guess = seconds / kMicro;
  if (guess * kMicro == seconds) return guess;
  double below = guess;
  double above = guess;
  for (int step = 0; step < 4; ++step) {
    below = std::nextafter(below, -std::numeric_limits<double>::infinity());
    above = std::nextafter(above, std::numeric_limits<double>::infinity());
    if (below * kMicro == seconds) return below;
    if (above * kMicro == seconds) return above;
  }
  return guess;
}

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
    columns[j] = ToDoubleArray(res[kKeys[j]], kKeys[j]);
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
    for (std::size_t i = 0; i < ntoas; ++i) {
      const double value = columns[j].data()[i];
      residuals.values[i * timing::kResidualColumns + j] =
          j == 6 ? SecondsToMicroseconds(value) : value;
    }
  }
  ThrowIfError(timing::WriteResiduals(path, residuals));
}

// --- par files ---------------------------------------------------------------

nb::object ParValueToPython(const timing::ParValue& value) {
  if (const auto* text = std::get_if<std::string>(&value)) {
    return nb::str(text->c_str());
  }
  if (const auto* integer = std::get_if<std::int64_t>(&value)) {
    return nb::int_(*integer);
  }
  if (const auto* real = std::get_if<double>(&value)) return nb::float_(*real);
  const Mjd& split = std::get<Mjd>(value);
  return nb::float_(static_cast<double>(split.day) + split.frac);
}

nb::object OptionalInt(const std::optional<std::int64_t>& value) {
  if (!value.has_value()) return nb::none();
  return nb::int_(*value);
}

nb::dict ReadPar(const std::filesystem::path& path) {
  const std::vector<timing::ParParam> params =
      ValueOrThrow(timing::ReadPar(path));
  nb::dict out;
  for (const timing::ParParam& param : params) {
    const char* key = param.key.c_str();
    if (timing::TakesSelector(param.key)) {
      nb::dict entry;
      nb::list selector;
      for (const std::string& token : param.selector) selector.append(token);
      entry["selector"] = selector;
      entry["value"] = ParValueToPython(param.value);
      entry["fit"] = OptionalInt(param.fit);
      entry["err"] = OrNone(param.error);
      if (!out.contains(key)) out[key] = nb::list();
      nb::borrow<nb::list>(out[key]).append(entry);
      continue;
    }
    out[key] = ParValueToPython(param.value);
    if (const auto* split = std::get_if<Mjd>(&param.value)) {
      out[(param.key + "_I").c_str()] = split->day;
      out[(param.key + "_F").c_str()] = split->frac;
    }
    if (param.fit) out[(param.key + "_FIT").c_str()] = *param.fit;
    if (param.error) out[(param.key + "_ERR").c_str()] = *param.error;
  }
  return out;
}

timing::ParValue PythonToParValue(nb::handle value, const std::string& key) {
  if (nb::isinstance<nb::str>(value)) return nb::cast<std::string>(value);
  if (nb::isinstance<nb::bool_>(value) || value.is_none()) {
    ThrowTypeError("WRONG TYPE FOR PAR KEY \"" + key + "\". ABORT.");
  }
  if (nb::isinstance<nb::int_>(value)) return nb::cast<std::int64_t>(value);
  double real = 0.0;
  if (!nb::try_cast(value, real)) {
    ThrowTypeError("WRONG TYPE FOR PAR KEY \"" + key + "\". ABORT.");
  }
  return real;
}

std::optional<std::int64_t> OptionalFit(nb::handle value,
                                        const std::string& key) {
  if (value.is_none()) return std::nullopt;
  std::int64_t fit = 0;
  if (nb::isinstance<nb::float_>(value) || !nb::try_cast(value, fit)) {
    ThrowTypeError("WRONG TYPE FOR FIT FLAG OF \"" + key + "\". ABORT.");
  }
  return fit;
}

std::optional<double> OptionalError(nb::handle value, const std::string& key) {
  if (value.is_none()) return std::nullopt;
  double error = 0.0;
  if (nb::isinstance<nb::str>(value) || !nb::try_cast(value, error)) {
    ThrowTypeError("WRONG TYPE FOR UNCERTAINTY OF \"" + key + "\". ABORT.");
  }
  return error;
}

bool IsDerivedParKey(const nb::dict& meta, const std::string& key) {
  for (std::string_view suffix : {"_ERR", "_FIT", "_I", "_F"}) {
    if (key.size() > suffix.size() && key.ends_with(suffix) &&
        meta.contains(key.substr(0, key.size() - suffix.size()).c_str())) {
      return true;
    }
  }
  return false;
}

void WritePar(const nb::dict& meta, const std::filesystem::path& path) {
  std::vector<timing::ParParam> params;
  for (auto [key_handle, value] : meta) {
    if (!nb::isinstance<nb::str>(key_handle)) {
      ThrowTypeError("PAR KEYS MUST BE STRINGS. ABORT.");
    }
    auto key = nb::cast<std::string>(key_handle);
    if (IsDerivedParKey(meta, key)) continue;
    if (nb::isinstance<nb::list>(value)) {
      for (nb::handle item : value) {
        if (!nb::isinstance<nb::dict>(item)) {
          ThrowTypeError("ENTRIES OF \"" + key + "\" MUST BE DICTS. ABORT.");
        }
        const auto entry = nb::borrow<nb::dict>(item);
        timing::ParParam param;
        param.key = key;
        if (entry.contains("selector")) {
          for (nb::handle token : entry["selector"]) {
            param.selector.push_back(nb::cast<std::string>(nb::str(token)));
          }
        }
        param.value = PythonToParValue(Require(entry, "value"), key);
        if (entry.contains("fit")) param.fit = OptionalFit(entry["fit"], key);
        if (entry.contains("err")) {
          param.error = OptionalError(entry["err"], key);
        }
        params.push_back(std::move(param));
      }
      continue;
    }
    timing::ParParam param;
    param.key = key;
    const std::string day_key = key + "_I";
    const std::string frac_key = key + "_F";
    if (meta.contains(day_key.c_str()) && meta.contains(frac_key.c_str())) {
      param.value = Mjd{RequireInt(meta, day_key.c_str()),
                        RequireDouble(meta, frac_key.c_str())};
    } else {
      param.value = PythonToParValue(value, key);
    }
    const std::string fit_key = key + "_FIT";
    const std::string error_key = key + "_ERR";
    if (meta.contains(fit_key.c_str())) {
      param.fit = OptionalFit(meta[fit_key.c_str()], key);
    }
    if (meta.contains(error_key.c_str())) {
      param.error = OptionalError(meta[error_key.c_str()], key);
    }
    params.push_back(std::move(param));
  }
  ThrowIfError(timing::WritePar(path, params));
}

}  // namespace

void BindTiming(nb::module_& m) {
  m.def("readpar", &ReadPar, nb::arg("path"),
        R"(Reads a TEMPO/TEMPO2 par file.

Each "KEY VALUE [FIT] [ERROR]" line gives KEY (a str, int or float), and
KEY_FIT and KEY_ERR when present. F0 and epochs (PEPOCH, TZRMJD, T0, ...)
also come as KEY_I (int) and KEY_F (the fraction), which keep every digit.
Jump and noise parameters (JUMP, EFAC, EQUAD, ECORR, T2EFAC, ...) give a
list of dicts with selector (e.g. ["-fe", "L-wide"] or ["MJD", "a", "b"]),
value, fit and err. Unknown keys are kept; values that are not numbers are
kept as text.

Args:
    path: Path to the file.

Returns:
    The parameters, in file order.

Raises:
    TypeError: If path is not a path.
    ValueError: If a jump or noise line is incomplete.
    OSError: If the file cannot be read.)");
  m.def("writepar", &WritePar, nb::arg("meta"), nb::arg("path"),
        R"(Writes a TEMPO/TEMPO2 par file.

Each parameter is written as "KEY VALUE [FIT] [ERROR]", from KEY_I and
KEY_F when present. The file is written atomically: on any error, nothing
is left at path.

Args:
    meta: The parameters, as returned by readpar.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or a value has the wrong type.
    ValueError: If a key or value cannot be written.
    OSError: If the file cannot be written.)");
  m.def("readpolycos", &ReadPolycos, nb::arg("path"),
        R"(Reads a TEMPO polycos file.

Args:
    path: Path to the file.

Returns:
    One (metadata, coefficients) pair per block. TMID comes as an integer
    day tmidi, a fractional day tmidf and the derived float tmid. doppler
    is a fraction (the file stores units of 1e-4). doppler, log10rms and
    binphz are None when absent. obs is an int for numeric site codes and a
    str otherwise.

Raises:
    TypeError: If path is not a path.
    ValueError: If the file is invalid or truncated.
    OSError: If the file cannot be read.)");
  m.def("writepolycos", &WritePolycos, nb::arg("polycos"), nb::arg("path"),
        R"(Writes a TEMPO polycos file, in TEMPO's column layout.

TMID is written from tmidi and tmidf when present. The file is written
atomically: on any error, nothing is left at path.

Args:
    polycos: (metadata, coefficients) pairs, as returned by readpolycos.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or a value has the wrong type.
    ValueError: If a key is missing, or ncoeff does not match the number
        of coefficients.
    OSError: If the file cannot be written.)");
  m.def("readtoas", &ReadToas, nb::arg("path"),
        nb::arg("fmt").none() = nb::none(),
        R"(Reads times of arrival (TOAs).

TEMPO2 ("FORMAT 1"), Princeton, Parkes and ITOA formats are supported, as
described in TEMPO's toa.txt. Comment lines, command lines (MODE, FORMAT,
INCLUDE, JUMP, ...) and blank lines are skipped.

Args:
    path: Path to the file.
    fmt: "tempo2", "princeton", "parkes" or "itoa" for every TOA line. If
        None, each line's format is recognised from its layout, as PINT
        does, and a "FORMAT 1" line switches to TEMPO2 format.

Returns:
    One dict per TOA, with toamjdi (int) and toamjdf (float) for the TOA,
    toaerr (us), freq (MHz), dm, obs, name, flags (the TEMPO2 flags, in
    file order, without the leading "-") and format.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is not a valid TOA, or fmt is unknown.
    OSError: If the file cannot be read.)");
  m.def("writetoas", &WriteToas, nb::arg("toas"), nb::arg("path"),
        nb::arg("fmt").none() = nb::none(),
        R"(Writes times of arrival (TOAs).

TEMPO2 files start with a "FORMAT 1" line; TEMPO2 cannot be mixed with the
other formats. The file is written atomically: on any error, nothing is
left at path.

Args:
    toas: TOAs, as returned by readtoas.
    path: Path of the file to write.
    fmt: The format to write every TOA in. If None, each TOA's format key
        is used (TEMPO2 if absent).

Raises:
    TypeError: If path is not a path, or a value has the wrong type.
    ValueError: If a key is missing, a value does not fit the format, or
        fmt is unknown.
    OSError: If the file cannot be written.)");
  m.def("readresiduals", &ReadResiduals, nb::arg("path"),
        R"(Reads TEMPO binary residuals (resid2.tmp).

Each TOA is a Fortran record of nine float64 values (TEMPO src/fit.f). The
byte order and the record-marker size (4 or 8 bytes) are detected.

Args:
    path: Path to the file.

Returns:
    endian, ntoas, and float64 arrays barytoas, postfitphz, postfittime,
    uncertainty (in seconds), prefitphz and the derived prefittime (prefit
    phase times the period implied by the postfit residuals). orbitphz,
    baryfreq, weight and ddm are present only when not all zero.

Raises:
    TypeError: If path is not a path.
    ValueError: If the file is not a residuals file, or is truncated.
    OSError: If the file cannot be read.)");
  m.def("writeresiduals", &WriteResiduals, nb::arg("res"), nb::arg("path"),
        R"(Writes TEMPO binary residuals, with 4-byte record markers.

Missing optional columns (orbitphz, baryfreq, weight, ddm) are written as
zeros; derived keys are ignored. The file is written atomically: on any
error, nothing is left at path.

Args:
    res: The residuals, as returned by readresiduals.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or a value has the wrong type.
    ValueError: If a required column is missing, or the columns have
        different lengths.
    OSError: If the file cannot be written.)");
}

}  // namespace priwo::bindings
