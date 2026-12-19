// Copyright 2026 The priwo Authors

#include "priwo/presto/inf.hpp"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "priwo/base/file.hpp"

namespace priwo::presto {
namespace {

constexpr std::string_view kNotes = "Any additional notes:";
constexpr std::string_view kEpochLabel = "Epoch of observation (MJD)";
constexpr std::string_view kOnOffPrefix = "On/Off bin pair #";
constexpr std::string_view kArtificial = "None (Artificial Data Set)";
constexpr std::size_t kEqualsColumn = 40;
constexpr std::size_t kMaxNumOnOff = 40;  // PRESTO's MAXNUMONOFF.

struct Spec {
  std::string_view label;
  std::string_view name;
  InfKind kind;
  const char* format;  // printf format for numbers; unused otherwise.
};

constexpr std::array kSpecs = {
    Spec{"Data file name without suffix", "filename", InfKind::kString, ""},
    Spec{"Telescope used", "telescope", InfKind::kString, ""},
    Spec{"Instrument used", "instrument", InfKind::kString, ""},
    Spec{"Object being observed", "object", InfKind::kString, ""},
    Spec{"J2000 Right Ascension (hh:mm:ss.ssss)", "ra", InfKind::kString, ""},
    Spec{"J2000 Declination     (dd:mm:ss.ssss)", "dec", InfKind::kString, ""},
    Spec{"Data observed by", "observer", InfKind::kString, ""},
    Spec{"Barycentered?           (1 yes, 0 no)", "barycentered",
         InfKind::kFlag, ""},
    Spec{"Number of bins in the time series", "nsamples", InfKind::kInt,
         "%-11.0f"},
    Spec{"Width of each time series bin (sec)", "samptime", InfKind::kDouble,
         "%.15g"},
    Spec{"Any breaks in the data? (1 yes, 0 no)", "breaks", InfKind::kFlag, ""},
    Spec{"Type of observation (EM band)", "emband", InfKind::kString, ""},
    Spec{"Beam diameter (arcsec)", "beamdiam", InfKind::kDouble, "%.0f"},
    Spec{"Dispersion measure (cm-3 pc)", "dm", InfKind::kDouble, "%.12g"},
    Spec{"Central freq of low channel (MHz)", "cfreq", InfKind::kDouble,
         "%.12g"},
    Spec{"Total bandwidth (MHz)", "bw", InfKind::kDouble, "%.12g"},
    Spec{"Number of channels", "nchannels", InfKind::kInt, "%lld"},
    Spec{"Channel bandwidth (MHz)", "chanwidth", InfKind::kDouble, "%.12g"},
    Spec{"Field-of-view diameter (arcsec)", "fov", InfKind::kDouble, "%.2f"},
    Spec{"Central energy (kev)", "cE", InfKind::kDouble, "%.1f"},
    Spec{"Energy bandpass (kev)", "bpE", InfKind::kDouble, "%.1f"},
    Spec{"Photometric filter used", "filter", InfKind::kString, ""},
    Spec{"Central wavelength (nm)", "cwaveln", InfKind::kDouble, "%.1f"},
    Spec{"Bandpass (nm)", "bandpass", InfKind::kDouble, "%.1f"},
    Spec{"Data analyzed by", "analyst", InfKind::kString, ""},
};

// Labels used by PRESTO before 2014.
constexpr std::array<std::pair<std::string_view, std::string_view>, 5>
    kLegacyLabels = {{
        {"Barycentered?           (1=yes, 0=no)",
         "Barycentered?           (1 yes, 0 no)"},
        {"Any breaks in the data? (1=yes, 0=no)",
         "Any breaks in the data? (1 yes, 0 no)"},
        {"Central freq of low channel (Mhz)",
         "Central freq of low channel (MHz)"},
        {"Total bandwidth (Mhz)", "Total bandwidth (MHz)"},
        {"Channel bandwidth (Mhz)", "Channel bandwidth (MHz)"},
    }};

const Spec* SpecForLabel(std::string_view label) {
  for (const Spec& spec : kSpecs) {
    if (spec.label == label) return &spec;
  }
  return nullptr;
}

const Spec* SpecForName(std::string_view name) {
  for (const Spec& spec : kSpecs) {
    if (spec.name == name) return &spec;
  }
  return nullptr;
}

std::string Quote(std::string_view text) {
  return "'" + std::string(text) + "'";
}

std::string QuoteList(const std::vector<std::string>& names) {
  std::string out = "[";
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (i > 0) out += ", ";
    out += Quote(names[i]);
  }
  return out + "]";
}

bool IsOnOffLabel(std::string_view label) {
  if (!label.starts_with(kOnOffPrefix)) return false;
  const std::string_view rest = Trim(label.substr(kOnOffPrefix.size()));
  if (rest.empty()) return false;
  for (char c : rest) {
    if (c < '0' || c > '9') return false;
  }
  return true;
}

Status InvalidValue(std::string_view value, std::string_view label) {
  return InvalidArgumentError("INVALID VALUE: " + Quote(value) + " FOR " +
                              Quote(label) + ". ABORT.");
}

StatusOr<OnOff> ParseOnOff(std::string_view value, std::string_view label) {
  const std::size_t comma = value.find(',');
  if (comma == std::string_view::npos ||
      value.find(',', comma + 1) != std::string_view::npos) {
    return InvalidValue(value, label);
  }
  const StatusOr<std::int64_t> on = ParseInt(value.substr(0, comma), label);
  const StatusOr<std::int64_t> off = ParseInt(value.substr(comma + 1), label);
  if (!on.ok() || !off.ok()) return InvalidValue(value, label);
  return OnOff{*on, *off};
}

StatusOr<InfValue> ParseValue(const Spec& spec, std::string_view value) {
  switch (spec.kind) {
    case InfKind::kString:
      return InfValue(std::string(value));
    case InfKind::kFlag: {
      const StatusOr<std::int64_t> flag = ParseInt(value, spec.label);
      if (!flag.ok()) return InvalidValue(value, spec.label);
      return InfValue(*flag != 0);
    }
    case InfKind::kInt: {
      const StatusOr<std::int64_t> number = ParseInt(value, spec.label);
      if (!number.ok()) return InvalidValue(value, spec.label);
      return InfValue(*number);
    }
    case InfKind::kDouble: {
      const StatusOr<double> number = ParseDouble(value, spec.label);
      if (!number.ok()) return InvalidValue(value, spec.label);
      return InfValue(*number);
    }
  }
  return InvalidValue(value, spec.label);
}

// The keys PRESTO writes for this telescope and band, in order. "mjd" is the
// epoch; "breaks" and "onoffs" are optional.
StatusOr<std::vector<std::string_view>> OrderedNames(const Inf& inf) {
  const InfValue* telescope = inf.Find("telescope");
  if (telescope == nullptr) {
    return InvalidArgumentError("MISSING KEY 'telescope'. ABORT.");
  }
  const auto* telescope_name = std::get_if<std::string>(telescope);
  const bool artificial =
      telescope_name != nullptr && *telescope_name == kArtificial;
  std::vector<std::string_view> names = {"filename", "telescope"};
  if (!artificial) {
    names.insert(names.end(), {"instrument", "object", "ra", "dec", "observer",
                               "mjd", "barycentered"});
  }
  names.insert(names.end(), {"nsamples", "samptime", "breaks", "onoffs"});
  if (!artificial) {
    names.emplace_back("emband");
    const InfValue* band_value = inf.Find("emband");
    if (band_value == nullptr) {
      return InvalidArgumentError("MISSING KEY 'emband'. ABORT.");
    }
    const auto* band = std::get_if<std::string>(band_value);
    const std::string band_name = band != nullptr ? *band : "";
    if (band_name == "X-ray" || band_name == "Gamma") {
      names.insert(names.end(), {"fov", "cE", "bpE"});
    } else if (band_name == "IR" || band_name == "UV" ||
               band_name == "Optical") {
      names.insert(names.end(), {"filter", "fov", "cwaveln", "bandpass"});
    } else if (band_name == "Radio") {
      names.insert(names.end(),
                   {"beamdiam", "dm", "cfreq", "bw", "nchannels", "chanwidth"});
    } else {
      return InvalidArgumentError("INVALID EM BAND " + Quote(band_name) +
                                  ". ABORT.");
    }
  }
  names.emplace_back("analyst");
  return names;
}

void AppendLine(std::string& out, std::string_view label,
                std::string_view value) {
  out += StrFormat(" %-39.*s=  ", static_cast<int>(label.size()), label.data());
  out += value;
  out += '\n';
}

StatusOr<std::string> FormatValue(const Spec& spec, const InfValue& value) {
  switch (spec.kind) {
    case InfKind::kString: {
      const auto* text = std::get_if<std::string>(&value);
      if (text == nullptr) break;
      const std::string_view trimmed = Trim(*text);
      if (trimmed.find('\n') != std::string_view::npos) {
        return InvalidArgumentError("NEWLINE IN VALUE FOR " + Quote(spec.name) +
                                    ". ABORT.");
      }
      return trimmed.empty() ? std::string("Unknown") : std::string(trimmed);
    }
    case InfKind::kFlag: {
      const auto* flag = std::get_if<bool>(&value);
      if (flag == nullptr) break;
      return std::string(*flag ? "1" : "0");
    }
    case InfKind::kInt:
    case InfKind::kDouble: {
      double number = 0.0;
      if (const auto* integer = std::get_if<std::int64_t>(&value)) {
        if (spec.name == "nchannels") {
          return StrFormat("%" PRId64, *integer);
        }
        number = static_cast<double>(*integer);
      } else if (const auto* real = std::get_if<double>(&value)) {
        if (spec.name == "nchannels") break;  // Must be an integer.
        number = *real;
      } else {
        break;
      }
      return StrFormat(spec.format, number);
    }
  }
  return TypeMismatchError("WRONG TYPE FOR KEY " + Quote(spec.name) +
                           ". ABORT.");
}

}  // namespace

const InfValue* Inf::Find(std::string_view name) const {
  for (const InfField& field : fields) {
    if (field.name == name) return &field.value;
  }
  return nullptr;
}

std::optional<InfKind> LookupInfName(std::string_view name) {
  const Spec* spec = SpecForName(name);
  if (spec == nullptr) return std::nullopt;
  return spec->kind;
}

StatusOr<Inf> ParseInf(std::string_view text) {
  Inf inf;
  std::vector<std::string_view> notes;
  bool in_notes = false;
  for (std::string_view line : SplitLines(text)) {
    if (in_notes) {
      notes.push_back(line);
      continue;
    }
    if (Trim(line) == kNotes) {
      in_notes = true;
      continue;
    }
    if (Trim(line).empty()) continue;
    std::string_view label;
    std::string_view value;
    if (line.size() > kEqualsColumn && line[kEqualsColumn] == '=') {
      label = line.substr(0, kEqualsColumn);
      value = line.substr(kEqualsColumn + 1);
    } else {
      const std::size_t equals = line.rfind('=');
      if (equals == std::string_view::npos) {
        return InvalidArgumentError("INVALID LINE: " + Quote(line) +
                                    " IN INF FILE. ABORT.");
      }
      label = line.substr(0, equals);
      value = line.substr(equals + 1);
    }
    label = Trim(label);
    value = Trim(value);
    for (const auto& [legacy, current] : kLegacyLabels) {
      if (label == legacy) label = current;
    }
    if (IsOnOffLabel(label)) {
      PRIWO_ASSIGN_OR_RETURN(const OnOff pair, ParseOnOff(value, label));
      inf.onoffs.push_back(pair);
    } else if (label == kEpochLabel) {
      const StatusOr<Mjd> mjd = ParseMjd(value, label);
      if (!mjd.ok()) return InvalidValue(value, label);
      inf.fields.emplace_back("mjd", *mjd);
    } else if (const Spec* spec = SpecForLabel(label)) {
      PRIWO_ASSIGN_OR_RETURN(InfValue parsed, ParseValue(*spec, value));
      inf.fields.emplace_back(std::string(spec->name), std::move(parsed));
    } else {
      return InvalidArgumentError("UNKNOWN KEY: " + Quote(label) +
                                  " IN INF FILE. ABORT.");
    }
  }
  if (!in_notes) {
    return InvalidArgumentError("NO " + Quote(kNotes) +
                                " LINE IN INF FILE. ABORT.");
  }
  for (std::string_view note : notes) {
    const std::string_view trimmed = Trim(note);
    if (trimmed.empty()) continue;
    if (!inf.notes.empty()) inf.notes += '\n';
    inf.notes += trimmed;
  }
  return inf;
}

StatusOr<std::string> FormatInf(const Inf& inf) {
  PRIWO_ASSIGN_OR_RETURN(const std::vector<std::string_view> names,
                         OrderedNames(inf));
  std::vector<std::string> missing;
  for (std::string_view name : names) {
    if (name == "breaks" || name == "onoffs") continue;
    if (name == "mjd") {
      if (inf.Find("mjd") == nullptr) {
        missing.emplace_back("mjdi");
        missing.emplace_back("mjdf");
      }
    } else if (inf.Find(name) == nullptr) {
      missing.emplace_back(name);
    }
  }
  if (!missing.empty()) {
    return InvalidArgumentError("MISSING KEYS " + QuoteList(missing) +
                                " IN META. ABORT.");
  }
  std::vector<std::string> unknown;
  for (const InfField& field : inf.fields) {
    bool known = false;
    for (std::string_view name : names) known = known || name == field.name;
    if (!known) unknown.push_back(field.name);
  }
  if (!unknown.empty()) {
    std::ranges::sort(unknown);
    return InvalidArgumentError("KEYS " + QuoteList(unknown) +
                                " NOT VALID FOR THIS INF FILE. ABORT.");
  }

  bool breaks = !inf.onoffs.empty();
  if (const InfValue* value = inf.Find("breaks")) {
    const auto* flag = std::get_if<bool>(value);
    if (flag == nullptr) {
      return TypeMismatchError("WRONG TYPE FOR KEY 'breaks'. ABORT.");
    }
    breaks = *flag;
  }
  if (breaks) {
    if (inf.onoffs.empty()) {
      return InvalidArgumentError(
          "BREAKS IS SET BUT NO ON/OFF PAIRS GIVEN. ABORT.");
    }
    if (inf.onoffs.size() >= kMaxNumOnOff) {
      return InvalidArgumentError(
          "PRESTO SUPPORTS FEWER THAN 40 ON/OFF PAIRS. ABORT.");
    }
  }

  std::string out;
  for (std::string_view name : names) {
    if (name == "mjd") {
      const auto* mjd = std::get_if<Mjd>(inf.Find("mjd"));
      if (mjd == nullptr) {
        return TypeMismatchError("WRONG TYPE FOR KEY 'mjd'. ABORT.");
      }
      if (!(mjd->frac >= 0.0 && mjd->frac < 1.0)) {
        return InvalidArgumentError(
            StrFormat("MJDF MUST BE IN [0, 1), GOT %.17g. ABORT.", mjd->frac));
      }
      AppendLine(out, kEpochLabel, FormatMjd(*mjd, 15));
    } else if (name == "breaks") {
      AppendLine(out, SpecForName(name)->label, breaks ? "1" : "0");
    } else if (name == "onoffs") {
      if (!breaks) continue;
      for (std::size_t i = 0; i < inf.onoffs.size(); ++i) {
        const std::string label = StrFormat("On/Off bin pair #%3zu", i + 1);
        AppendLine(out, label,
                   StrFormat("%-11.0f, %-11.0f",
                             static_cast<double>(inf.onoffs[i].first),
                             static_cast<double>(inf.onoffs[i].second)));
      }
    } else {
      const Spec* spec = SpecForName(name);
      PRIWO_ASSIGN_OR_RETURN(const std::string value,
                             FormatValue(*spec, *inf.Find(name)));
      AppendLine(out, spec->label, value);
    }
  }
  out += ' ';
  out += kNotes;
  out += '\n';
  std::size_t start = 0;
  while (true) {
    const std::size_t end = inf.notes.find('\n', start);
    out += "    ";
    out += std::string_view(inf.notes).substr(start, end - start);
    out += '\n';
    if (end == std::string::npos) break;
    start = end + 1;
  }
  out += '\n';
  return out;
}

StatusOr<Inf> ReadInf(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseInf(text);
}

Status WriteInf(const std::filesystem::path& path, const Inf& inf) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatInf(inf));
  return WriteWholeFile(path, text);
}

std::filesystem::path InfPathFor(const std::filesystem::path& path) {
  std::filesystem::path inf = path;
  inf.replace_extension(".inf");
  return inf;
}

}  // namespace priwo::presto
