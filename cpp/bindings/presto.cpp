// Copyright 2026 The priwo Authors
//
// Python bindings for PRESTO files.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/string.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "bindings/bindings.hpp"
#include "bindings/convert.hpp"
#include "priwo/base/endian.hpp"
#include "priwo/base/file.hpp"
#include "priwo/base/text.hpp"
#include "priwo/presto/bestprof.hpp"
#include "priwo/presto/inf.hpp"
#include "priwo/presto/pfd.hpp"
#include "priwo/presto/series.hpp"

namespace nb = nanobind;

namespace priwo::bindings {
namespace {

using DoubleArray = nb::ndarray<const double, nb::c_contig, nb::device::cpu>;

std::span<const double> AsSpan(const DoubleArray& array) {
  return {array.data(), array.size()};
}

// Reads the next `count` doubles of a .pfd file into a new numpy array.
OutputArray ReadArray(InputFile& file, Endian endian,
                      std::vector<std::size_t> shape) {
  std::size_t count = 1;
  for (std::size_t extent : shape) count *= extent;
  OwnedBuffer buffer(count * sizeof(double));
  auto bytes = buffer.bytes();
  ThrowIfError(presto::ReadPfdArray(
      file, endian,
      std::span<double>(reinterpret_cast<double*>(bytes.data()), count)));
  std::vector<std::int64_t> strides(shape.size());
  std::int64_t stride = 1;
  for (std::size_t axis = shape.size(); axis-- > 0;) {
    strides[axis] = stride;
    stride *= static_cast<std::int64_t>(shape[axis]);
  }
  return std::move(buffer).Release(DType::kFloat64, std::move(shape),
                                   std::move(strides));
}

nb::dict PeriodsToDict(const presto::PfdPeriods& periods) {
  nb::dict out;
  out["power"] = periods.power;
  out["p"] = periods.p;
  out["pd"] = periods.pd;
  out["pdd"] = periods.pdd;
  return out;
}

nb::dict FoldToDict(const presto::PfdPeriods& fold) {
  const double f = fold.p;
  const double fd = fold.pd;
  const double fdd = fold.pdd;
  nb::dict out;
  out["power"] = fold.power;
  out["f"] = f;
  out["p"] = f == 0.0 ? 0.0 : 1.0 / f;
  out["fd"] = fd;
  out["pd"] = f == 0.0 ? 0.0 : -fd / (f * f);
  out["fdd"] = fdd;
  out["pdd"] = f == 0.0 ? 0.0 : 2.0 * fd * fd / (f * f * f) - fdd / (f * f);
  return out;
}

nb::dict ReadPfd(const std::filesystem::path& path) {
  InputFile file = ValueOrThrow(InputFile::Open(path));
  const presto::PfdHeader pfd = ValueOrThrow(presto::ReadPfdHeader(file));
  const auto npart = static_cast<std::size_t>(pfd.npart);
  const auto nsub = static_cast<std::size_t>(pfd.nsub);
  const auto nbins = static_cast<std::size_t>(pfd.nbins);

  nb::dict meta;
  meta["ndms"] = pfd.ndms;
  meta["nperiods"] = pfd.nperiods;
  meta["npdots"] = pfd.npdots;
  meta["nsub"] = pfd.nsub;
  meta["npart"] = pfd.npart;
  meta["nbins"] = pfd.nbins;
  meta["nprofs"] = static_cast<std::int64_t>(pfd.nsub) * pfd.npart;
  meta["nchan"] = pfd.nchan;
  meta["pstep"] = pfd.pstep;
  meta["pdstep"] = pfd.pdstep;
  meta["dmstep"] = pfd.dmstep;
  meta["ndmfact"] = pfd.ndmfact;
  meta["npfact"] = pfd.npfact;
  meta["filename"] = pfd.filename;
  meta["candname"] = pfd.candname;
  meta["telescope"] = pfd.telescope;
  meta["pgdev"] = pfd.pgdev;
  meta["ra"] = pfd.ra;
  meta["dec"] = pfd.dec;
  meta["tsamp"] = pfd.tsamp;
  meta["startT"] = pfd.start_t;
  meta["endT"] = pfd.end_t;
  meta["tepoch"] = pfd.tepoch;
  meta["bepoch"] = pfd.bepoch;
  meta["avgvoverc"] = pfd.avgvoverc;
  meta["lofreq"] = pfd.lofreq;
  meta["chanwid"] = pfd.chanwid;
  meta["bestdm"] = pfd.bestdm;
  meta["topo"] = PeriodsToDict(pfd.topo);
  meta["bary"] = PeriodsToDict(pfd.bary);
  meta["fold"] = FoldToDict(pfd.fold);
  nb::dict orbital;
  orbital["p"] = pfd.orbital.p;
  orbital["e"] = pfd.orbital.e;
  orbital["x"] = pfd.orbital.x;
  orbital["w"] = pfd.orbital.w;
  orbital["t"] = pfd.orbital.t;
  orbital["pd"] = pfd.orbital.pd;
  orbital["wd"] = pfd.orbital.wd;
  meta["orbital"] = orbital;
  meta["dms"] =
      ReadArray(file, pfd.endian, {static_cast<std::size_t>(pfd.ndms)});
  meta["periods"] =
      ReadArray(file, pfd.endian, {static_cast<std::size_t>(pfd.nperiods)});
  meta["pdots"] =
      ReadArray(file, pfd.endian, {static_cast<std::size_t>(pfd.npdots)});
  meta["profs"] = ReadArray(file, pfd.endian, {npart, nsub, nbins});
  meta["stats"] = ReadArray(file, pfd.endian, {npart, nsub, 7});
  meta["endian"] = std::string(EndianName(pfd.endian));
  return meta;
}

std::int32_t RequireInt32(const nb::dict& meta, const char* key) {
  const std::int64_t value = RequireInt(meta, key);
  if (value < INT32_MIN || value > INT32_MAX) {
    ThrowValueError(std::string("VALUE OF KEY \"") + key +
                    "\" OUT OF RANGE. ABORT.");
  }
  return static_cast<std::int32_t>(value);
}

presto::PfdPeriods DictToPeriods(const nb::dict& meta, const char* key,
                                 bool fold) {
  const nb::dict block = RequireDict(meta, key);
  presto::PfdPeriods periods;
  periods.power = RequireDouble(block, "power");
  periods.p = RequireDouble(block, fold ? "f" : "p");
  periods.pd = RequireDouble(block, fold ? "fd" : "pd");
  periods.pdd = RequireDouble(block, fold ? "fdd" : "pdd");
  return periods;
}

void WritePfd(const nb::dict& meta, const DoubleArray& dms,
              const DoubleArray& periods, const DoubleArray& pdots,
              const DoubleArray& profs, const DoubleArray& stats,
              const std::filesystem::path& path) {
  presto::PfdHeader pfd;
  pfd.ndms = RequireInt32(meta, "ndms");
  pfd.nperiods = RequireInt32(meta, "nperiods");
  pfd.npdots = RequireInt32(meta, "npdots");
  pfd.nsub = RequireInt32(meta, "nsub");
  pfd.npart = RequireInt32(meta, "npart");
  pfd.nbins = RequireInt32(meta, "nbins");
  pfd.nchan = RequireInt32(meta, "nchan");
  pfd.pstep = RequireInt32(meta, "pstep");
  pfd.pdstep = RequireInt32(meta, "pdstep");
  pfd.dmstep = RequireInt32(meta, "dmstep");
  pfd.ndmfact = RequireInt32(meta, "ndmfact");
  pfd.npfact = RequireInt32(meta, "npfact");
  pfd.filename = RequireString(meta, "filename");
  pfd.candname = RequireString(meta, "candname");
  pfd.telescope = RequireString(meta, "telescope");
  pfd.pgdev = RequireString(meta, "pgdev");
  pfd.ra = RequireString(meta, "ra");
  pfd.dec = RequireString(meta, "dec");
  pfd.tsamp = RequireDouble(meta, "tsamp");
  pfd.start_t = RequireDouble(meta, "startT");
  pfd.end_t = RequireDouble(meta, "endT");
  pfd.tepoch = RequireDouble(meta, "tepoch");
  pfd.bepoch = RequireDouble(meta, "bepoch");
  pfd.avgvoverc = RequireDouble(meta, "avgvoverc");
  pfd.lofreq = RequireDouble(meta, "lofreq");
  pfd.chanwid = RequireDouble(meta, "chanwid");
  pfd.bestdm = RequireDouble(meta, "bestdm");
  pfd.topo = DictToPeriods(meta, "topo", /*fold=*/false);
  pfd.bary = DictToPeriods(meta, "bary", /*fold=*/false);
  pfd.fold = DictToPeriods(meta, "fold", /*fold=*/true);
  const nb::dict orbital = RequireDict(meta, "orbital");
  pfd.orbital.p = RequireDouble(orbital, "p");
  pfd.orbital.e = RequireDouble(orbital, "e");
  pfd.orbital.x = RequireDouble(orbital, "x");
  pfd.orbital.w = RequireDouble(orbital, "w");
  pfd.orbital.t = RequireDouble(orbital, "t");
  pfd.orbital.pd = RequireDouble(orbital, "pd");
  pfd.orbital.wd = RequireDouble(orbital, "wd");
  pfd.endian = ValueOrThrow(ParseEndian(GetString(meta, "endian", "little")));
  const presto::PfdArrays arrays{AsSpan(dms), AsSpan(periods), AsSpan(pdots),
                                 AsSpan(profs), AsSpan(stats)};
  ThrowIfError(presto::WritePfd(path, pfd, arrays));
}

// --- bestprof ---------------------------------------------------------------

nb::object OrNone(const std::optional<double>& value) {
  if (!value.has_value()) return nb::none();
  return nb::float_(*value);
}

void PutEpoch(nb::dict& meta, const char* key, const std::optional<Mjd>& mjd) {
  const std::string name(key);
  if (!mjd.has_value()) {
    meta[key] = nb::none();
    return;
  }
  meta[key] = static_cast<double>(mjd->day) + mjd->frac;
  meta[(name + "i").c_str()] = mjd->day;
  meta[(name + "f").c_str()] = mjd->frac;
}

void PutMeasured(nb::dict& meta, const char* key,
                 const std::optional<presto::Measured>& measured) {
  if (!measured.has_value()) {
    meta[key] = nb::none();
    return;
  }
  meta[key] = measured->value;
  meta[(std::string(key) + "_err").c_str()] = measured->error;
}

nb::tuple ReadBpf(const std::filesystem::path& path) {
  const presto::Bestprof bpf = ValueOrThrow(presto::ReadBestprof(path));
  nb::dict meta;
  meta["filename"] = bpf.filename;
  meta["candidate"] = bpf.candidate;
  meta["telescope"] = bpf.telescope;
  PutEpoch(meta, "tepoch", bpf.tepoch);
  PutEpoch(meta, "bepoch", bpf.bepoch);
  meta["tsamp"] = bpf.tsamp;
  meta["nsamp"] = bpf.nsamp;
  meta["datamean"] = bpf.datamean;
  meta["datastdv"] = bpf.datastdv;
  meta["nbins"] = bpf.nbins;
  meta["profmean"] = bpf.profmean;
  meta["profstdv"] = bpf.profstdv;
  meta["redchisqr"] = bpf.redchisqr;
  meta["prob"] = bpf.prob;
  meta["sigma"] = bpf.sigma;
  if (bpf.dm.has_value()) meta["dm"] = *bpf.dm;
  PutMeasured(meta, "ptopo", bpf.ptopo);
  PutMeasured(meta, "pdtopo", bpf.pdtopo);
  PutMeasured(meta, "pddtopo", bpf.pddtopo);
  PutMeasured(meta, "pbary", bpf.pbary);
  PutMeasured(meta, "pdbary", bpf.pdbary);
  PutMeasured(meta, "pddbary", bpf.pddbary);
  meta["porb"] = OrNone(bpf.porb);
  meta["asinibyc"] = OrNone(bpf.asinibyc);
  meta["eccentricity"] = OrNone(bpf.eccentricity);
  meta["w"] = OrNone(bpf.w);
  meta["tperi"] = OrNone(bpf.tperi);
  OwnedBuffer buffer(bpf.profile.size() * sizeof(double));
  std::memcpy(buffer.bytes().data(), bpf.profile.data(),
              bpf.profile.size() * sizeof(double));
  OutputArray data =
      std::move(buffer).Release(DType::kFloat64, {bpf.profile.size()}, {1});
  return nb::make_tuple(meta, data);
}

bool IsMissing(const nb::dict& meta, const char* key) {
  return !meta.contains(key) || meta[key].is_none();
}

std::optional<double> OptionalDouble(const nb::dict& meta, const char* key) {
  if (IsMissing(meta, key)) return std::nullopt;
  return RequireDouble(meta, key);
}

std::optional<Mjd> OptionalEpoch(const nb::dict& meta, const char* key) {
  if (IsMissing(meta, key)) return std::nullopt;
  const std::string day_key = std::string(key) + "i";
  const std::string frac_key = std::string(key) + "f";
  if (meta.contains(day_key.c_str()) && meta.contains(frac_key.c_str())) {
    return Mjd{RequireInt(meta, day_key.c_str()),
               RequireDouble(meta, frac_key.c_str())};
  }
  // Only the float is available: split it, at float64 precision.
  const double value = RequireDouble(meta, key);
  const double day = std::floor(value);
  return Mjd{static_cast<std::int64_t>(day), value - day};
}

std::optional<presto::Measured> OptionalMeasured(const nb::dict& meta,
                                                 const char* key) {
  if (IsMissing(meta, key)) return std::nullopt;
  const std::string error_key = std::string(key) + "_err";
  return presto::Measured{RequireDouble(meta, key),
                          RequireDouble(meta, error_key.c_str())};
}

void WriteBpf(const nb::dict& meta, const DoubleArray& data,
              const std::filesystem::path& path) {
  presto::Bestprof bpf;
  bpf.filename = RequireString(meta, "filename");
  bpf.candidate = RequireString(meta, "candidate");
  bpf.telescope = RequireString(meta, "telescope");
  bpf.tepoch = OptionalEpoch(meta, "tepoch");
  bpf.bepoch = OptionalEpoch(meta, "bepoch");
  bpf.tsamp = RequireDouble(meta, "tsamp");
  bpf.nsamp = RequireInt(meta, "nsamp");
  bpf.datamean = RequireDouble(meta, "datamean");
  bpf.datastdv = RequireDouble(meta, "datastdv");
  bpf.nbins = RequireInt(meta, "nbins");
  bpf.profmean = RequireDouble(meta, "profmean");
  bpf.profstdv = RequireDouble(meta, "profstdv");
  bpf.redchisqr = RequireDouble(meta, "redchisqr");
  bpf.prob = OptionalDouble(meta, "prob").value_or(0.0);
  bpf.sigma = RequireDouble(meta, "sigma");
  bpf.dm = OptionalDouble(meta, "dm");
  bpf.ptopo = OptionalMeasured(meta, "ptopo");
  bpf.pdtopo = OptionalMeasured(meta, "pdtopo");
  bpf.pddtopo = OptionalMeasured(meta, "pddtopo");
  bpf.pbary = OptionalMeasured(meta, "pbary");
  bpf.pdbary = OptionalMeasured(meta, "pdbary");
  bpf.pddbary = OptionalMeasured(meta, "pddbary");
  bpf.porb = OptionalDouble(meta, "porb");
  bpf.asinibyc = OptionalDouble(meta, "asinibyc");
  bpf.eccentricity = OptionalDouble(meta, "eccentricity");
  bpf.w = OptionalDouble(meta, "w");
  bpf.tperi = OptionalDouble(meta, "tperi");
  bpf.profile.assign(data.data(), data.data() + data.size());
  ThrowIfError(presto::WriteBestprof(path, bpf));
}

// --- inf, dat, fft -----------------------------------------------------------

nb::dict InfToDict(const presto::Inf& inf) {
  nb::dict meta;
  for (const presto::InfField& field : inf.fields) {
    const char* key = field.name.c_str();
    if (const auto* mjd = std::get_if<Mjd>(&field.value)) {
      meta["mjdi"] = mjd->day;
      meta["mjdf"] = mjd->frac;
      meta["mjd"] = static_cast<double>(mjd->day) + mjd->frac;
    } else if (const auto* flag = std::get_if<bool>(&field.value)) {
      meta[key] = *flag;
    } else if (const auto* integer = std::get_if<std::int64_t>(&field.value)) {
      meta[key] = *integer;
    } else if (const auto* real = std::get_if<double>(&field.value)) {
      meta[key] = *real;
    } else if (const auto* text = std::get_if<std::string>(&field.value)) {
      meta[key] = *text;
    }
  }
  nb::list onoffs;
  for (const presto::OnOff& pair : inf.onoffs) {
    nb::list item;
    item.append(pair.first);
    item.append(pair.second);
    onoffs.append(item);
  }
  meta["onoffs"] = onoffs;
  meta["notes"] = inf.notes;
  return meta;
}

std::int64_t ToInt64(nb::handle value, const std::string& what) {
  std::int64_t integer = 0;
  if (nb::isinstance<nb::float_>(value)) {
    const auto real = nb::cast<double>(value);
    if (real == static_cast<double>(static_cast<std::int64_t>(real))) {
      return static_cast<std::int64_t>(real);
    }
  } else if (nb::try_cast(value, integer)) {
    return integer;
  }
  ThrowTypeError("WRONG TYPE FOR " + what + ". ABORT.");
}

presto::Inf DictToInf(const nb::dict& meta) {
  presto::Inf inf;
  for (auto [key_handle, value] : meta) {
    if (!nb::isinstance<nb::str>(key_handle)) {
      ThrowTypeError("INF KEYS MUST BE STRINGS. ABORT.");
    }
    auto key = nb::cast<std::string>(key_handle);
    if (key == "mjd" || key == "mjdi" || key == "mjdf" || key == "onoffs" ||
        key == "notes") {
      continue;
    }
    const std::optional<presto::InfKind> kind = presto::LookupInfName(key);
    presto::InfValue converted;
    if (!kind.has_value()) {
      converted = std::monostate();
    } else if (*kind == presto::InfKind::kString) {
      converted = nb::cast<std::string>(nb::str(value));
    } else if (*kind == presto::InfKind::kFlag) {
      converted = PyObject_IsTrue(value.ptr()) == 1;
    } else if (*kind == presto::InfKind::kInt &&
               !nb::isinstance<nb::float_>(value)) {
      converted = RequireInt(meta, key.c_str());
    } else {
      converted = RequireDouble(meta, key.c_str());
    }
    inf.fields.push_back({key, std::move(converted)});
  }
  if (meta.contains("mjdi") && meta.contains("mjdf")) {
    inf.fields.push_back(
        {"mjd", Mjd{RequireInt(meta, "mjdi"), RequireDouble(meta, "mjdf")}});
  }
  if (meta.contains("onoffs")) {
    for (nb::handle pair : nb::iter(meta["onoffs"])) {
      if (nb::len(pair) != 2) {
        ThrowValueError("EACH ON/OFF PAIR MUST HAVE TWO VALUES. ABORT.");
      }
      inf.onoffs.emplace_back(ToInt64(pair[0], "ON/OFF PAIR"),
                              ToInt64(pair[1], "ON/OFF PAIR"));
    }
  }
  if (meta.contains("notes")) {
    inf.notes = nb::cast<std::string>(nb::str(meta["notes"]));
  }
  return inf;
}

nb::dict ReadInfFile(const std::filesystem::path& path) {
  return InfToDict(ValueOrThrow(presto::ReadInf(path)));
}

void WriteInfFile(const nb::dict& meta, const std::filesystem::path& path) {
  ThrowIfError(presto::WriteInf(path, DictToInf(meta)));
}

nb::tuple ReadSeries(const std::filesystem::path& path,
                     presto::SeriesKind kind) {
  const presto::Inf inf =
      ValueOrThrow(presto::ReadInf(presto::InfPathFor(path)));
  InputFile file = ValueOrThrow(InputFile::Open(path));
  const std::size_t count =
      ValueOrThrow(presto::PlanSeriesRead(inf, kind, file.Remaining()));
  const DType dtype = presto::SeriesDType(kind);
  OwnedBuffer buffer(count * ItemSize(dtype));
  ThrowIfError(presto::ReadSeriesData(file, kind, buffer.bytes()));
  OutputArray data = std::move(buffer).Release(dtype, {count}, {1});
  return nb::make_tuple(InfToDict(inf), data);
}

void WriteSeries(const nb::dict& meta, const InputArray& data,
                 const std::filesystem::path& path, presto::SeriesKind kind) {
  ThrowIfError(
      presto::WriteSeries(path, DictToInf(meta), kind, ToArrayView(data)));
}

}  // namespace

void BindPresto(nb::module_& m) {
  m.def("readinf", &ReadInfFile, nb::arg("path"));
  m.def("writeinf", &WriteInfFile, nb::arg("meta"), nb::arg("path"));
  m.def(
      "readdat",
      [](const std::filesystem::path& path) {
        return ReadSeries(path, presto::SeriesKind::kDat);
      },
      nb::arg("path"));
  m.def(
      "readfft",
      [](const std::filesystem::path& path) {
        return ReadSeries(path, presto::SeriesKind::kFft);
      },
      nb::arg("path"));
  m.def(
      "writedat",
      [](const nb::dict& meta, const InputArray& data,
         const std::filesystem::path& path) {
        WriteSeries(meta, data, path, presto::SeriesKind::kDat);
      },
      nb::arg("meta"), nb::arg("data"), nb::arg("path"));
  m.def(
      "writefft",
      [](const nb::dict& meta, const InputArray& data,
         const std::filesystem::path& path) {
        WriteSeries(meta, data, path, presto::SeriesKind::kFft);
      },
      nb::arg("meta"), nb::arg("data"), nb::arg("path"));
  m.def("readbpf", &ReadBpf, nb::arg("path"));
  m.def("writebpf", &WriteBpf, nb::arg("meta"), nb::arg("data"),
        nb::arg("path"));
  m.def("readpfd", &ReadPfd, nb::arg("path"));
  m.def("writepfd", &WritePfd, nb::arg("meta"), nb::arg("dms"),
        nb::arg("periods"), nb::arg("pdots"), nb::arg("profs"),
        nb::arg("stats"), nb::arg("path"));
}

}  // namespace priwo::bindings
