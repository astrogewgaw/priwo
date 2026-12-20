// Copyright 2026 The priwo Authors
//
// Python bindings for TEMPO/TEMPO2 files: polycos, TOAs and residuals.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>

#include <algorithm>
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
  const timing::PolycoFile file = ValueOrThrow(timing::ReadPolycos(path));
  nb::list out;
  for (const timing::Polyco& polyco : file.blocks) {
    nb::dict meta;
    meta["psr"] = polyco.psr;
    meta["date"] = polyco.date;
    meta["utc"] = polyco.utc;
    meta["tmidi"] = polyco.tmid.day;
    meta["tmidf"] = polyco.tmid.frac;
    meta["tmid"] = static_cast<double>(polyco.tmid.day) + polyco.tmid.frac;
    meta["dm"] = polyco.dm;
    meta["doppler"] = OrNone(polyco.doppler);
    meta["log10rms"] = OrNone(polyco.log10rms);
    meta["refphzi"] = polyco.refphz.day;
    meta["refphzf"] = polyco.refphz.frac;
    meta["refphz"] =
        static_cast<double>(polyco.refphz.day) + polyco.refphz.frac;
    meta["f0"] = polyco.f0;
    meta["obs"] = polyco.obs;
    meta["dataspan"] = polyco.dataspan;
    meta["ncoeff"] = polyco.coeffs.size();
    meta["obsfreq"] = polyco.obsfreq;
    meta["binphz"] = OrNone(polyco.binphz);
    meta["binfreq"] = OrNone(polyco.binfreq);
    nb::list raw;
    for (const std::string& line : polyco.raw) raw.append(line);
    meta["raw"] = raw;
    meta["crlf"] = file.crlf;
    meta["final_newline"] = file.final_newline;
    out.append(nb::make_tuple(meta, NewDoubleArray(polyco.coeffs)));
  }
  return out;
}

Mjd SplitDouble(double value) {
  const double day = std::floor(value);
  return Mjd{static_cast<std::int64_t>(day), value - day};
}

Mjd RequireSplit(const nb::dict& meta, const char* key) {
  const std::string day_key = std::string(key) + "i";
  const std::string frac_key = std::string(key) + "f";
  if (meta.contains(day_key.c_str()) && meta.contains(frac_key.c_str())) {
    return Mjd{RequireInt(meta, day_key.c_str()),
               RequireDouble(meta, frac_key.c_str())};
  }
  return SplitDouble(RequireDouble(meta, key));
}

void WritePolycos(const nb::list& polycos, const std::filesystem::path& path) {
  timing::PolycoFile file;
  bool first = true;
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
    polyco.tmid = RequireSplit(meta, "tmid");
    polyco.dm = RequireDouble(meta, "dm");
    polyco.doppler = OptionalDouble(meta, "doppler");
    polyco.log10rms = OptionalDouble(meta, "log10rms");
    polyco.refphz = RequireSplit(meta, "refphz");
    polyco.f0 = RequireDouble(meta, "f0");
    polyco.obs = nb::cast<std::string>(nb::str(Require(meta, "obs")));
    polyco.dataspan = RequireInt(meta, "dataspan");
    polyco.obsfreq = RequireDouble(meta, "obsfreq");
    polyco.binphz = OptionalDouble(meta, "binphz");
    polyco.binfreq = OptionalDouble(meta, "binfreq");
    polyco.coeffs.assign(coeffs.data(), coeffs.data() + coeffs.size());
    if (meta.contains("ncoeff") &&
        std::cmp_not_equal(RequireInt(meta, "ncoeff"), polyco.coeffs.size())) {
      ThrowValueError(
          "NCOEFF (= " + std::to_string(RequireInt(meta, "ncoeff")) +
          ") DOES NOT MATCH " + std::to_string(polyco.coeffs.size()) +
          " COEFFICIENTS. ABORT.");
    }
    if (meta.contains("raw")) {
      for (nb::handle line : nb::iter(meta["raw"])) {
        polyco.raw.push_back(nb::cast<std::string>(nb::str(line)));
      }
    }
    if (first) {
      if (meta.contains("crlf")) {
        file.crlf = PyObject_IsTrue(meta["crlf"].ptr()) == 1;
      }
      if (meta.contains("final_newline")) {
        file.final_newline = PyObject_IsTrue(meta["final_newline"].ptr()) == 1;
      }
      first = false;
    }
    file.blocks.push_back(std::move(polyco));
  }
  ThrowIfError(timing::WritePolycos(path, file));
}

// --- TOAs --------------------------------------------------------------------

std::optional<timing::ToaFormat> ToFormat(
    const std::optional<std::string>& name) {
  if (!name.has_value()) return std::nullopt;
  return ValueOrThrow(timing::ParseToaFormat(*name));
}

const char* KindName(timing::ToaLineKind kind) {
  switch (kind) {
    case timing::ToaLineKind::kToa:
      return "toa";
    case timing::ToaLineKind::kCommand:
      return "command";
    case timing::ToaLineKind::kComment:
      return "comment";
    case timing::ToaLineKind::kBlank:
      return "blank";
  }
  return "blank";
}

nb::list ReadToas(const std::filesystem::path& path) {
  const timing::ToaFile file = ValueOrThrow(timing::ReadToas(path));
  const std::string eol = file.crlf ? "\r\n" : "\n";
  nb::list out;
  for (std::size_t i = 0; i < file.lines.size(); ++i) {
    const timing::ToaLine& line = file.lines[i];
    nb::dict item;
    item["kind"] = KindName(line.kind);
    if (line.kind == timing::ToaLineKind::kToa) {
      const timing::Toa& toa = line.toa;
      item["format"] = std::string(timing::ToaFormatName(toa.format));
      item["name"] = toa.name;
      item["freq"] = toa.freq;
      item["toamjdi"] = toa.mjd.day;
      item["toamjdf"] = toa.mjd.frac;
      item["toaerr"] = toa.error;
      item["obs"] = toa.obs;
      item["dm"] = OrNone(toa.dm);
      item["phase"] = OrNone(toa.phase);
      nb::dict flags;
      for (const auto& [key, value] : toa.flags) flags[key.c_str()] = value;
      item["flags"] = flags;
      item["decimals"] = toa.decimals;
      item["raw"] =
          toa.raw ? nb::object(nb::str(toa.raw->c_str())) : nb::none();
    } else {
      item["text"] = line.text;
    }
    const bool last = i + 1 == file.lines.size();
    item["eol"] = last && !file.final_newline ? "" : eol;
    out.append(item);
  }
  return out;
}

void WriteToas(const nb::list& toas, const std::filesystem::path& path,
               const std::optional<std::string>& fmt) {
  const std::optional<timing::ToaFormat> format = ToFormat(fmt);
  timing::ToaFile file;
  bool has_format_1 = false;
  std::string last_eol = "\n";
  for (nb::handle item : toas) {
    if (!nb::isinstance<nb::dict>(item)) {
      ThrowTypeError("EACH TOA FILE ENTRY MUST BE A DICT. ABORT.");
    }
    const auto meta = nb::borrow<nb::dict>(item);
    const std::string kind = GetString(meta, "kind", "toa");
    last_eol = GetString(meta, "eol", "\n");
    if (last_eol == "\r\n") file.crlf = true;
    timing::ToaLine line;
    if (kind != "toa") {
      if (kind == "command") {
        line.kind = timing::ToaLineKind::kCommand;
      } else if (kind == "comment") {
        line.kind = timing::ToaLineKind::kComment;
      } else if (kind == "blank") {
        line.kind = timing::ToaLineKind::kBlank;
      } else {
        ThrowValueError("UNKNOWN TOA LINE KIND \"" + kind + "\". ABORT.");
      }
      line.text = RequireString(meta, "text");
      const std::vector<std::string_view> tokens = SplitWhitespace(line.text);
      if (line.kind == timing::ToaLineKind::kCommand && tokens.size() > 1 &&
          ToUpper(tokens[0]) == "FORMAT" && tokens[1] == "1") {
        has_format_1 = true;
      }
      file.lines.push_back(std::move(line));
      continue;
    }
    timing::Toa& toa = line.toa;
    toa.format = timing::ToaFormat::kTempo2;
    if (meta.contains("format")) {
      toa.format =
          ValueOrThrow(timing::ParseToaFormat(RequireString(meta, "format")));
    }
    if (format) toa.format = *format;
    toa.name = meta.contains("name") ? RequireString(meta, "name") : "";
    toa.freq = RequireDouble(meta, "freq");
    toa.mjd = Mjd{RequireInt(meta, "toamjdi"), RequireDouble(meta, "toamjdf")};
    toa.error = RequireDouble(meta, "toaerr");
    toa.obs = nb::cast<std::string>(nb::str(Require(meta, "obs")));
    toa.dm = OptionalDouble(meta, "dm");
    toa.phase = OptionalDouble(meta, "phase");
    if (meta.contains("flags")) {
      const nb::dict flags = RequireDict(meta, "flags");
      for (auto [key, value] : flags) {
        toa.flags.emplace_back(nb::cast<std::string>(nb::str(key)),
                               nb::cast<std::string>(nb::str(value)));
      }
    }
    // Without decimals, the most each format has room for.
    toa.decimals = meta.contains("decimals")
                       ? static_cast<std::size_t>(RequireInt(meta, "decimals"))
                       : (toa.format == timing::ToaFormat::kTempo2 ? 15 : 13);
    if (meta.contains("raw") && !meta["raw"].is_none()) {
      toa.raw = RequireString(meta, "raw");
    }
    file.lines.push_back(std::move(line));
  }
  file.final_newline = !last_eol.empty();
  if (format == timing::ToaFormat::kTempo2 && !has_format_1) {
    timing::ToaLine command;
    command.kind = timing::ToaLineKind::kCommand;
    command.text = "FORMAT 1";
    file.lines.insert(file.lines.begin(), std::move(command));
  }
  ThrowIfError(timing::WriteToas(path, file));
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
  out["markersize"] = residuals.marker_size;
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
  if (res.contains("markersize")) {
    residuals.marker_size =
        static_cast<std::size_t>(RequireInt(res, "markersize"));
  }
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

// The typed fit flag: an int, or the text if it is not one; None if absent.
nb::object FitToPython(const std::optional<std::string>& fit) {
  if (!fit) return nb::none();
  const StatusOr<std::int64_t> flag = ParseInt(*fit, "fit");
  if (flag.ok()) return nb::int_(*flag);
  return nb::str(fit->c_str());
}

// The typed uncertainty: a float, or the text if it is not one.
nb::object ErrorToPython(const std::optional<std::string>& error) {
  if (!error) return nb::none();
  const StatusOr<double> value = ParseDouble(*error, "uncertainty");
  if (value.ok()) return nb::float_(*value);
  return nb::str(error->c_str());
}

nb::list StringList(const std::vector<std::string>& items) {
  nb::list out;
  for (const std::string& item : items) out.append(item);
  return out;
}

nb::object OptionalString(const std::optional<std::string>& text) {
  if (!text) return nb::none();
  return nb::str(text->c_str());
}

nb::dict ReadPar(const std::filesystem::path& path) {
  const timing::ParFile file = ValueOrThrow(timing::ReadPar(path));
  nb::dict out;
  nb::list lines;
  for (const timing::ParLine& line : file.lines) {
    nb::dict entry;
    if (line.kind != timing::ParLineKind::kParam) {
      entry["kind"] =
          line.kind == timing::ParLineKind::kComment ? "comment" : "blank";
      entry["text"] = line.text;
      lines.append(entry);
      continue;
    }
    const timing::ParParam& param = line.param;
    entry["kind"] = "param";
    entry["name"] = param.name;
    entry["selector"] = StringList(param.selector);
    entry["value"] = param.value;
    entry["fit"] = OptionalString(param.fit);
    entry["err"] = OptionalString(param.error);
    entry["extra"] = StringList(param.extra);
    entry["raw"] = OptionalString(param.raw);
    lines.append(entry);

    const char* key = param.name.c_str();
    const timing::ParValue value =
        timing::TypeParValue(param.name, param.value);
    if (timing::TakesSelector(param.name)) {
      nb::dict item;
      item["selector"] = StringList(param.selector);
      item["value"] = ParValueToPython(value);
      item["fit"] = FitToPython(param.fit);
      item["err"] = ErrorToPython(param.error);
      if (!out.contains(key)) out[key] = nb::list();
      nb::borrow<nb::list>(out[key]).append(item);
      continue;
    }
    if (out.contains(key)) continue;  // Later duplicates stay in "lines".
    out[key] = ParValueToPython(value);
    if (const auto* split = std::get_if<Mjd>(&value)) {
      out[(param.name + "_I").c_str()] = split->day;
      out[(param.name + "_F").c_str()] = split->frac;
    }
    if (param.fit) out[(param.name + "_FIT").c_str()] = FitToPython(param.fit);
    if (param.error) {
      out[(param.name + "_ERR").c_str()] = ErrorToPython(param.error);
    }
  }
  out["lines"] = lines;
  out["crlf"] = file.crlf;
  out["final_newline"] = file.final_newline;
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

std::optional<std::string> FitText(nb::handle value, const std::string& key) {
  if (value.is_none()) return std::nullopt;
  if (nb::isinstance<nb::str>(value)) return nb::cast<std::string>(value);
  std::int64_t fit = 0;
  if (nb::isinstance<nb::float_>(value) || !nb::try_cast(value, fit)) {
    ThrowTypeError("WRONG TYPE FOR FIT FLAG OF \"" + key + "\". ABORT.");
  }
  return std::to_string(fit);
}

std::optional<std::string> ErrorText(nb::handle value, const std::string& key) {
  if (value.is_none()) return std::nullopt;
  if (nb::isinstance<nb::str>(value)) return nb::cast<std::string>(value);
  double error = 0.0;
  if (!nb::try_cast(value, error)) {
    ThrowTypeError("WRONG TYPE FOR UNCERTAINTY OF \"" + key + "\". ABORT.");
  }
  return FormatShortest(error);
}

nb::object Get(const nb::dict& meta, const std::string& key) {
  if (!meta.contains(key.c_str())) return nb::none();
  return nb::borrow(meta[key.c_str()]);
}

bool IsReservedParKey(const nb::dict& meta, const std::string& key) {
  if (key == "lines" || key == "crlf" || key == "final_newline") return true;
  for (std::string_view suffix : {"_ERR", "_FIT", "_I", "_F"}) {
    if (key.size() > suffix.size() && key.ends_with(suffix) &&
        meta.contains(key.substr(0, key.size() - suffix.size()).c_str())) {
      return true;
    }
  }
  return false;
}

// Applies a typed value to a parameter's text, if it changed.
void ApplyValue(timing::ParParam& param, nb::handle value,
                const std::string& key) {
  const nb::object before =
      ParValueToPython(timing::TypeParValue(param.name, param.value));
  if (!before.equal(value)) {
    param.value =
        ValueOrThrow(timing::FormatParValue(PythonToParValue(value, key)));
  }
}

void ApplyFitAndError(timing::ParParam& param, nb::handle fit, nb::handle error,
                      const std::string& key) {
  if (!FitToPython(param.fit).equal(fit)) param.fit = FitText(fit, key);
  if (!ErrorToPython(param.error).equal(error)) {
    param.error = ErrorText(error, key);
  }
}

// Applies the typed value of a plain parameter (KEY, KEY_I/KEY_F).
void ApplyPlain(timing::ParParam& param, const nb::dict& meta,
                const std::string& key) {
  const timing::ParValue before = timing::TypeParValue(key, param.value);
  const std::string day_key = key + "_I";
  const std::string frac_key = key + "_F";
  const bool has_split =
      meta.contains(day_key.c_str()) && meta.contains(frac_key.c_str());
  if (has_split) {
    const Mjd split{RequireInt(meta, day_key.c_str()),
                    RequireDouble(meta, frac_key.c_str())};
    const auto* old = std::get_if<Mjd>(&before);
    const bool split_changed =
        old == nullptr || old->day != split.day || old->frac != split.frac;
    if (split_changed) {
      param.value = ValueOrThrow(timing::FormatParValue(split));
      return;
    }
  }
  ApplyValue(param, meta[key.c_str()], key);
}

timing::ParParam NewParam(const std::string& key, nb::handle value,
                          nb::handle fit, nb::handle error,
                          const nb::dict* meta) {
  timing::ParParam param;
  param.name = key;
  const std::string day_key = key + "_I";
  const std::string frac_key = key + "_F";
  if (meta != nullptr && meta->contains(day_key.c_str()) &&
      meta->contains(frac_key.c_str())) {
    param.value = ValueOrThrow(
        timing::FormatParValue(Mjd{RequireInt(*meta, day_key.c_str()),
                                   RequireDouble(*meta, frac_key.c_str())}));
  } else {
    param.value =
        ValueOrThrow(timing::FormatParValue(PythonToParValue(value, key)));
  }
  param.fit = FitText(fit, key);
  param.error = ErrorText(error, key);
  return param;
}

std::vector<std::string> Selector(nb::handle item) {
  std::vector<std::string> out;
  if (item.is_none()) return out;
  for (nb::handle token : nb::iter(item)) {
    out.push_back(nb::cast<std::string>(nb::str(token)));
  }
  return out;
}

nb::dict RequireEntry(nb::handle item, const std::string& key) {
  if (!nb::isinstance<nb::dict>(item)) {
    ThrowTypeError("ENTRIES OF \"" + key + "\" MUST BE DICTS. ABORT.");
  }
  return nb::borrow<nb::dict>(item);
}

void WritePar(const nb::dict& meta, const std::filesystem::path& path) {
  timing::ParFile file;
  if (meta.contains("crlf")) {
    file.crlf = PyObject_IsTrue(meta["crlf"].ptr()) == 1;
  }
  if (meta.contains("final_newline")) {
    file.final_newline = PyObject_IsTrue(meta["final_newline"].ptr()) == 1;
  }
  std::vector<std::string> seen;
  std::vector<std::pair<std::string, std::size_t>> used;  // Selector lists.
  auto used_count = [&](const std::string& key) -> std::size_t& {
    for (auto& [name, count] : used) {
      if (name == key) return count;
    }
    used.emplace_back(key, 0);
    return used.back().second;
  };
  if (meta.contains("lines")) {
    for (nb::handle item : nb::iter(meta["lines"])) {
      const nb::dict entry = RequireEntry(item, "lines");
      const std::string kind = RequireString(entry, "kind");
      timing::ParLine line;
      if (kind == "comment" || kind == "blank") {
        line.kind = kind == "comment" ? timing::ParLineKind::kComment
                                      : timing::ParLineKind::kBlank;
        line.text = RequireString(entry, "text");
        file.lines.push_back(std::move(line));
        continue;
      }
      if (kind != "param") {
        ThrowValueError("UNKNOWN PAR LINE KIND \"" + kind + "\". ABORT.");
      }
      timing::ParParam& param = line.param;
      param.name = RequireString(entry, "name");
      param.selector = Selector(Get(entry, "selector"));
      param.value = RequireString(entry, "value");
      param.fit = FitText(Get(entry, "fit"), param.name);
      param.error = ErrorText(Get(entry, "err"), param.name);
      param.extra = Selector(Get(entry, "extra"));
      if (!Get(entry, "raw").is_none()) param.raw = RequireString(entry, "raw");
      const std::string& key = param.name;
      if (timing::TakesSelector(key)) {
        const nb::object list = Get(meta, key);
        std::size_t& index = used_count(key);
        if (list.is_none() || !nb::isinstance<nb::list>(list) ||
            index >= nb::len(list)) {
          continue;  // Removed.
        }
        const nb::dict typed = RequireEntry(list[index++], key);
        const std::vector<std::string> selector =
            Selector(Get(typed, "selector"));
        if (selector != param.selector) param.selector = selector;
        ApplyValue(param, Require(typed, "value"), key);
        ApplyFitAndError(param, Get(typed, "fit"), Get(typed, "err"), key);
      } else if (std::ranges::find(seen, key) != seen.end()) {
        // A later duplicate: written from its own fields.
      } else {
        seen.push_back(key);
        if (!meta.contains(key.c_str())) continue;  // Removed.
        ApplyPlain(param, meta, key);
        ApplyFitAndError(param, Get(meta, key + "_FIT"),
                         Get(meta, key + "_ERR"), key);
      }
      file.lines.push_back(std::move(line));
    }
  }
  // Parameters that are not in "lines" yet.
  for (auto [key_handle, value] : meta) {
    if (!nb::isinstance<nb::str>(key_handle)) {
      ThrowTypeError("PAR KEYS MUST BE STRINGS. ABORT.");
    }
    const auto key = nb::cast<std::string>(key_handle);
    if (IsReservedParKey(meta, key)) continue;
    if (timing::TakesSelector(key) && nb::isinstance<nb::list>(value)) {
      std::size_t& index = used_count(key);
      for (; index < nb::len(value); ++index) {
        const nb::dict typed = RequireEntry(value[index], key);
        timing::ParLine line;
        line.param = NewParam(key, Require(typed, "value"), Get(typed, "fit"),
                              Get(typed, "err"), nullptr);
        line.param.selector = Selector(Get(typed, "selector"));
        file.lines.push_back(std::move(line));
      }
      continue;
    }
    if (std::ranges::find(seen, key) != seen.end()) continue;
    seen.push_back(key);
    timing::ParLine line;
    line.param = NewParam(key, value, Get(meta, key + "_FIT"),
                          Get(meta, key + "_ERR"), &meta);
    file.lines.push_back(std::move(line));
  }
  ThrowIfError(timing::WritePar(path, file));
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
kept as text. If a name appears more than once, the first is used.

lines holds every line in order: parameters (with their text: name,
selector, value, fit, err, extra and raw), comments and blank lines; crlf
and final_newline record the line style. writepar uses them to reproduce
the file byte for byte.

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

The lines in meta["lines"] are written as they were, except parameters
whose typed values changed, which are reformatted, and parameters removed
from meta, which are dropped. Parameters that are not in lines are added at
the end, as "KEY VALUE [FIT] [ERROR]" (from KEY_I and KEY_F when present).
The file is written atomically: on any error, nothing is left at path.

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
    One (metadata, coefficients) pair per block. TMID and the reference
    phase come as an integer part (tmidi, refphzi), a fraction (tmidf,
    refphzf) and a derived float (tmid, refphz). doppler is a fraction (the
    file stores units of 1e-4). doppler, log10rms, binphz and binfreq are
    None when absent; obs is the site code as text. raw holds the block's
    lines as read, and crlf and final_newline the file's line style, so
    that an unchanged file is written back byte for byte.

Raises:
    TypeError: If path is not a path.
    ValueError: If the file is invalid or truncated.
    OSError: If the file cannot be read.)");
  m.def("writepolycos", &WritePolycos, nb::arg("polycos"), nb::arg("path"),
        R"(Writes a TEMPO polycos file, in TEMPO's column layout.

A block whose values match its raw lines is written as it was; any other
block is written in TEMPO's layout, with TMID and the reference phase from
their integer parts and fractions when present. The line style comes from
the first block. The file is written atomically: on any error, nothing is
left at path.

Args:
    polycos: (metadata, coefficients) pairs, as returned by readpolycos.
    path: Path of the file to write.

Raises:
    TypeError: If path is not a path, or a value has the wrong type.
    ValueError: If a key is missing, or ncoeff does not match the number
        of coefficients.
    OSError: If the file cannot be written.)");
  m.def("readtoas", &ReadToas, nb::arg("path"),
        R"(Reads a times-of-arrival (TOA) file.

TEMPO2 ("FORMAT 1"), Princeton, Parkes and ITOA lines are supported, as
described in TEMPO's toa.txt; each line's format is recognised from its
layout, as PINT does, and a "FORMAT 1" command switches to TEMPO2.

Args:
    path: Path to the file.

Returns:
    One dict per line, in order, with kind "toa", "command", "comment" or
    "blank", and eol, the line's terminator ("" after a last line without
    one). Other lines keep their text. A TOA has format, name, freq (MHz),
    toamjdi (int) and toamjdf (float) for the TOA, toaerr (us), obs, dm
    (DM correction, Princeton and ITOA) and phase (phase offset, Parkes),
    each None when absent, flags (the TEMPO2 flags, in order, without the
    leading "-"), decimals (the digits written after the point) and raw,
    the line as read, so that writetoas reproduces the file byte for byte.

Raises:
    TypeError: If path is not a path.
    ValueError: If a line is not a valid TOA, command or comment.
    OSError: If the file cannot be read.)");
  m.def("writetoas", &WriteToas, nb::arg("toas"), nb::arg("path"),
        nb::arg("fmt").none() = nb::none(),
        R"(Writes a times-of-arrival (TOA) file.

A TOA whose fields match its raw text is written as it was; any other TOA
is formatted afresh, and an error is raised rather than shifting columns
if a field does not fit. Other lines are written verbatim. The file is
written atomically: on any error, nothing is left at path.

Args:
    toas: Lines, as returned by readtoas.
    path: Path of the file to write.
    fmt: "tempo2", "princeton", "parkes" or "itoa" to convert every TOA to
        that format (a "FORMAT 1" line is added for TEMPO2 if there is
        none). If None, each TOA keeps its format.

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
    endian, markersize (4 or 8), ntoas, and float64 arrays barytoas, postfitphz, postfittime,
    uncertainty (in seconds), prefitphz and the derived prefittime (prefit
    phase times the period implied by the postfit residuals). orbitphz,
    baryfreq, weight and ddm are present only when not all zero.

Raises:
    TypeError: If path is not a path.
    ValueError: If the file is not a residuals file, or is truncated.
    OSError: If the file cannot be read.)");
  m.def("writeresiduals", &WriteResiduals, nb::arg("res"), nb::arg("path"),
        R"(Writes TEMPO binary residuals.

Record markers are res["markersize"] bytes long (4 if absent).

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
