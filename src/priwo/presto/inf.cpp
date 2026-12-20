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
    Spec{"Number of bins in the time series", "nsamples", InfKind::kInt, ""},
    Spec{"Width of each time series bin (sec)", "samptime", InfKind::kDouble,
         "%.15g"},
    Spec{"Any breaks in the data? (1 yes, 0 no)", "breaks", InfKind::kFlag, ""},
    Spec{"Type of observation (EM band)", "emband", InfKind::kString, ""},
    Spec{"Beam diameter (arcsec)", "beamdiam", InfKind::kDouble, "%.0f"},
    Spec{"Dispersion measure (cm-3 pc)", "dm", InfKind::kDouble, "%.12g"},
    Spec{"Central freq of low channel (MHz)", "cfreq", InfKind::kDouble,
         "%.12g"},
    Spec{"Total bandwidth (MHz)", "bw", InfKind::kDouble, "%.12g"},
    Spec{"Number of channels", "nchannels", InfKind::kInt, ""},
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
  return label.starts_with("On/Off bin pair");
}

Status InvalidValue(std::string_view value, std::string_view label) {
  return InvalidArgumentError("INVALID VALUE: " + Quote(value) + " FOR " +
                              Quote(label) + ". ABORT.");
}

// "on, off": PRESTO writes them with "%-11.0f", so they are parsed as
// numbers and truncated to integers.
StatusOr<OnOff> ParseOnOff(std::string_view value, std::string_view label) {
  const std::size_t comma = value.find(',');
  if (comma == std::string_view::npos) return InvalidValue(value, label);
  const StatusOr<double> on = ParseDouble(value.substr(0, comma), label);
  const StatusOr<double> off = ParseDouble(value.substr(comma + 1), label);
  if (!on.ok() || !off.ok()) return InvalidValue(value, label);
  return OnOff{static_cast<std::int64_t>(*on), static_cast<std::int64_t>(*off)};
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
      if (spec.name == "nsamples") {
        // Written with "%-11.0f": read as a number.
        const StatusOr<double> number = ParseDouble(value, spec.label);
        if (!number.ok()) return InvalidValue(value, spec.label);
        return InfValue(static_cast<std::int64_t>(*number));
      }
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

std::string BandName(const Inf& inf) {
  const InfValue* value = inf.Find("emband");
  if (value == nullptr) return "";
  const auto* band = std::get_if<std::string>(value);
  return band != nullptr ? *band : "";
}

bool IsArtificial(const Inf& inf) {
  const InfValue* telescope = inf.Find("telescope");
  const auto* name =
      telescope == nullptr ? nullptr : std::get_if<std::string>(telescope);
  return name != nullptr && *name == kArtificial;
}

// The fields of an EM band, in PRESTO's order.
std::vector<std::string_view> BandNames(std::string_view band) {
  if (band == "Radio") {
    return {"beamdiam", "dm", "cfreq", "bw", "nchannels", "chanwidth"};
  }
  if (band == "X-ray" || band == "Gamma") return {"fov", "cE", "bpE"};
  return {"filter", "fov", "cwaveln", "bandpass"};
}

// The keys PRESTO writes for this telescope and band, in order. "mjd" is the
// epoch; "breaks" and "onoffs" are written from the on/off pairs.
StatusOr<std::vector<std::string_view>> OrderedNames(const Inf& inf) {
  if (inf.Find("telescope") == nullptr) {
    return InvalidArgumentError("MISSING KEY 'telescope'. ABORT.");
  }
  const bool artificial = IsArtificial(inf);
  std::vector<std::string_view> names = {"filename", "telescope"};
  if (!artificial) {
    names.insert(names.end(), {"instrument", "object", "ra", "dec", "observer",
                               "mjd", "barycentered"});
  }
  names.insert(names.end(), {"nsamples", "samptime", "breaks", "onoffs"});
  if (!artificial) {
    if (inf.Find("emband") == nullptr) {
      return InvalidArgumentError("MISSING KEY 'emband'. ABORT.");
    }
    names.emplace_back("emband");
    for (std::string_view name : BandNames(BandName(inf))) {
      names.push_back(name);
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
      if (text->find('\n') != std::string::npos) {
        return InvalidArgumentError("NEWLINE IN VALUE FOR " + Quote(spec.name) +
                                    ". ABORT.");
      }
      return *text;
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
        if (spec.kind == InfKind::kInt) {
          return StrFormat(spec.name == "nsamples" ? "%-11" PRId64 : "%" PRId64,
                           *integer);
        }
        number = static_cast<double>(*integer);
      } else if (const auto* real = std::get_if<double>(&value)) {
        if (spec.kind == InfKind::kInt) break;  // Must be an integer.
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

// Applies the pre-2014 labels.
std::string Label(std::string_view label, bool legacy) {
  std::string out(label);
  if (!legacy) return out;
  for (const auto& [old_label, current] : kLegacyLabels) {
    if (out == current) out = old_label;
  }
  return out;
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

StatusOr<Inf> ParseInf(std::string_view raw_text) {
  Inf inf;
  inf.crlf = raw_text.find("\r\n") != std::string_view::npos;
  std::string normalised(raw_text);
  if (inf.crlf) {
    std::string out;
    for (std::size_t i = 0; i < normalised.size(); ++i) {
      if (normalised[i] == '\r' && i + 1 < normalised.size() &&
          normalised[i + 1] == '\n') {
        continue;
      }
      out += normalised[i];
    }
    normalised = std::move(out);
  }
  const std::string_view text = normalised;
  const std::size_t notes_at = text.find(" " + std::string(kNotes));
  if (notes_at == std::string_view::npos) {
    return InvalidArgumentError("NO " + Quote(kNotes) +
                                " LINE IN INF FILE. ABORT.");
  }
  bool seen_epoch = false;
  for (std::string_view line : SplitLines(text.substr(0, notes_at))) {
    if (Trim(line).empty()) continue;
    std::size_t equals = kEqualsColumn;
    if (line.size() <= kEqualsColumn || line[kEqualsColumn] != '=') {
      equals = line.rfind('=');
      if (equals == std::string_view::npos) {
        return InvalidArgumentError("INVALID LINE: " + Quote(line) +
                                    " IN INF FILE. ABORT.");
      }
    }
    std::string_view label = Trim(line.substr(0, equals));
    std::string_view value = Trim(line.substr(equals + 1));
    if (value.empty()) value = "Unknown";
    for (const auto& [legacy, current] : kLegacyLabels) {
      if (label == legacy) {
        label = current;
        inf.legacy_labels = true;
      }
    }
    if (IsOnOffLabel(label)) {
      PRIWO_ASSIGN_OR_RETURN(const OnOff pair, ParseOnOff(value, label));
      inf.onoffs.push_back(pair);
    } else if (label == kEpochLabel) {
      const std::size_t dot = value.find('.');
      const StatusOr<Mjd> mjd = ParseMjd(value, label);
      if (dot == std::string_view::npos || !mjd.ok()) {
        return InvalidValue(value, label);
      }
      inf.fields.push_back({"mjd", *mjd});
      seen_epoch = true;
    } else if (const Spec* spec = SpecForLabel(label)) {
      PRIWO_ASSIGN_OR_RETURN(InfValue parsed, ParseValue(*spec, value));
      inf.fields.push_back({std::string(spec->name), std::move(parsed)});
    } else {
      return InvalidArgumentError("UNKNOWN KEY: " + Quote(label) +
                                  " IN INF FILE. ABORT.");
    }
  }
  // The breaks flag follows the on/off pairs, as in PRESTO.
  for (InfField& field : inf.fields) {
    if (field.name == "breaks") field.value = !inf.onoffs.empty();
  }
  if (!IsArtificial(inf) && !seen_epoch) {
    return InvalidArgumentError("NO " + Quote(kEpochLabel) +
                                " IN INF FILE. ABORT.");
  }
  // Every field must belong to this telescope and band, and every field of
  // the band must be there.
  PRIWO_ASSIGN_OR_RETURN(const std::vector<std::string_view> names,
                         OrderedNames(inf));
  for (const InfField& field : inf.fields) {
    if (std::ranges::find(names, field.name) == names.end()) {
      return InvalidArgumentError(
          "UNKNOWN KEY: " + Quote(SpecForName(field.name)->label) +
          " IN INF FILE. ABORT.");
    }
  }
  if (!IsArtificial(inf)) {
    for (std::string_view name : BandNames(BandName(inf))) {
      if (inf.Find(name) == nullptr) {
        return InvalidArgumentError("NO " + Quote(SpecForName(name)->label) +
                                    " IN INF FILE. ABORT.");
      }
    }
  }
  // PRESTO writes "    %s\n\n" after the notes label.
  std::string_view notes = text.substr(notes_at);
  const std::size_t newline = notes.find('\n');
  notes = newline == std::string_view::npos ? std::string_view()
                                            : notes.substr(newline + 1);
  if (notes.starts_with("    ")) notes.remove_prefix(4);
  if (notes.ends_with("\n\n")) notes.remove_suffix(2);
  inf.notes = std::string(notes);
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
    if (std::ranges::find(names, field.name) == names.end()) {
      unknown.push_back(field.name);
    }
  }
  if (!unknown.empty()) {
    std::ranges::sort(unknown);
    return InvalidArgumentError("KEYS " + QuoteList(unknown) +
                                " NOT VALID FOR THIS INF FILE. ABORT.");
  }

  const bool legacy = inf.legacy_labels;
  std::string out;
  for (std::string_view name : names) {
    if (name == "mjd") {
      const auto* mjd = std::get_if<Mjd>(inf.Find("mjd"));
      if (mjd == nullptr) {
        return TypeMismatchError("WRONG TYPE FOR KEY 'mjd'. ABORT.");
      }
      // PRESTO prints the fraction with "%.15f" and keeps the digits after
      // the point.
      const std::string frac = StrFormat("%.15f", mjd->frac);
      const std::size_t dot = frac.find('.');
      AppendLine(out, kEpochLabel,
                 StrFormat("%" PRId64, mjd->day) +
                     (dot == std::string::npos ? "." : frac.substr(dot)));
    } else if (name == "breaks") {
      AppendLine(out, Label(SpecForName(name)->label, legacy),
                 inf.onoffs.empty() ? "0" : "1");
    } else if (name == "onoffs") {
      for (std::size_t i = 0; i < inf.onoffs.size(); ++i) {
        const std::string label = StrFormat("On/Off bin pair #%3zu", i + 1);
        AppendLine(out, label,
                   StrFormat("%-11" PRId64 ", %-11" PRId64, inf.onoffs[i].first,
                             inf.onoffs[i].second));
      }
    } else {
      const Spec* spec = SpecForName(name);
      PRIWO_ASSIGN_OR_RETURN(const std::string value,
                             FormatValue(*spec, *inf.Find(name)));
      AppendLine(out, Label(spec->label, legacy), value);
    }
  }
  out += ' ';
  out += kNotes;
  out += "\n    ";
  out += inf.notes;
  out += "\n\n";
  if (!inf.crlf) return out;
  std::string crlf;
  for (char c : out) {
    if (c == '\n') crlf += '\r';
    crlf += c;
  }
  return crlf;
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
