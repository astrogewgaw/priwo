// Copyright 2026 The priwo Authors

#include "priwo/presto/bestprof.hpp"

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "priwo/base/file.hpp"

namespace priwo::presto {
namespace {

constexpr std::string_view kNotAvailable = "N/A";
constexpr std::string_view kRule =
    "######################################################";
// "# " + a 16-character label + " " + the separator ('=' or '<').
constexpr std::size_t kSeparatorColumn = 19;

struct HeaderLine {
  std::string_view label;
  char separator = '=';
  std::string_view value;
};

StatusOr<HeaderLine> SplitHeaderLine(std::string_view line) {
  HeaderLine out;
  std::size_t separator = kSeparatorColumn;
  if (line.size() <= separator ||
      (line[separator] != '=' && line[separator] != '<')) {
    // Not PRESTO's fixed layout: fall back to the first " = " or " < ".
    separator = line.find(" = ");
    if (separator == std::string_view::npos) separator = line.find(" < ");
    if (separator == std::string_view::npos) {
      return InvalidArgumentError("INVALID LINE IN BESTPROF FILE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
    ++separator;
  }
  out.label = Trim(line.substr(1, separator - 1));
  out.separator = line[separator];
  out.value = Trim(line.substr(separator + 1));
  return out;
}

StatusOr<std::optional<double>> ParseOptional(std::string_view text,
                                              std::string_view what) {
  if (text == kNotAvailable) return std::optional<double>();
  PRIWO_ASSIGN_OR_RETURN(const double value, ParseDouble(text, what));
  return std::optional<double>(value);
}

StatusOr<std::optional<Mjd>> ParseEpoch(std::string_view text,
                                        std::string_view what) {
  if (text == kNotAvailable) return std::optional<Mjd>();
  PRIWO_ASSIGN_OR_RETURN(const Mjd mjd, ParseMjd(text, what));
  return std::optional<Mjd>(mjd);
}

StatusOr<std::optional<Measured>> ParseMeasured(std::string_view text,
                                                std::string_view what) {
  if (text == kNotAvailable) return std::optional<Measured>();
  const std::size_t split = text.find("+/-");
  if (split == std::string_view::npos) {
    return InvalidArgumentError("MISSING UNCERTAINTY FOR " + ToUpper(what) +
                                " IN BESTPROF FILE. ABORT.");
  }
  Measured measured;
  PRIWO_ASSIGN_OR_RETURN(measured.value,
                         ParseDouble(text.substr(0, split), what));
  PRIWO_ASSIGN_OR_RETURN(measured.error,
                         ParseDouble(text.substr(split + 3), what));
  return std::optional<Measured>(measured);
}

// Parses "0   (~112.9 sigma)".
Status ParseProbability(std::string_view text, Bestprof& out) {
  const std::size_t open = text.find("(~");
  const std::size_t close = text.find(" sigma)");
  if (open == std::string_view::npos || close == std::string_view::npos ||
      close < open) {
    return InvalidArgumentError("INVALID PROB(NOISE) IN BESTPROF FILE. ABORT.");
  }
  PRIWO_ASSIGN_OR_RETURN(out.prob,
                         ParseDouble(text.substr(0, open), "Prob(Noise)"));
  PRIWO_ASSIGN_OR_RETURN(
      out.sigma, ParseDouble(text.substr(open + 2, close - open - 2), "sigma"));
  return OkStatus();
}

Status ParseField(const HeaderLine& line, Bestprof& out) {
  const std::string_view label = line.label;
  const std::string_view value = line.value;
  if (label == "Input file") {
    out.filename = std::string(value);
  } else if (label == "Candidate") {
    out.candidate = std::string(value);
  } else if (label == "Telescope") {
    out.telescope = std::string(value);
  } else if (label == "Epoch_topo") {
    PRIWO_ASSIGN_OR_RETURN(out.tepoch, ParseEpoch(value, label));
  } else if (label == "Epoch_bary" || label == "Epoch_bary (MJD)") {
    PRIWO_ASSIGN_OR_RETURN(out.bepoch, ParseEpoch(value, label));
  } else if (label == "T_sample") {
    PRIWO_ASSIGN_OR_RETURN(out.tsamp, ParseDouble(value, label));
  } else if (label == "Data Folded") {
    PRIWO_ASSIGN_OR_RETURN(out.nsamp, ParseInt(value, label));
  } else if (label == "Data Avg") {
    PRIWO_ASSIGN_OR_RETURN(out.datamean, ParseDouble(value, label));
  } else if (label == "Data StdDev") {
    PRIWO_ASSIGN_OR_RETURN(out.datastdv, ParseDouble(value, label));
  } else if (label == "Profile Bins") {
    PRIWO_ASSIGN_OR_RETURN(out.nbins, ParseInt(value, label));
  } else if (label == "Profile Avg") {
    PRIWO_ASSIGN_OR_RETURN(out.profmean, ParseDouble(value, label));
  } else if (label == "Profile StdDev") {
    PRIWO_ASSIGN_OR_RETURN(out.profstdv, ParseDouble(value, label));
  } else if (label == "Reduced chi-sqr") {
    PRIWO_ASSIGN_OR_RETURN(out.redchisqr, ParseDouble(value, label));
  } else if (label == "Prob(Noise)") {
    PRIWO_RETURN_IF_ERROR(ParseProbability(value, out));
  } else if (label == "Best DM") {
    PRIWO_ASSIGN_OR_RETURN(out.dm, ParseOptional(value, label));
  } else if (label == "P_topo (ms)") {
    PRIWO_ASSIGN_OR_RETURN(out.ptopo, ParseMeasured(value, label));
  } else if (label == "P'_topo (s/s)") {
    PRIWO_ASSIGN_OR_RETURN(out.pdtopo, ParseMeasured(value, label));
  } else if (label == "P''_topo (s/s^2)") {
    PRIWO_ASSIGN_OR_RETURN(out.pddtopo, ParseMeasured(value, label));
  } else if (label == "P_bary (ms)") {
    PRIWO_ASSIGN_OR_RETURN(out.pbary, ParseMeasured(value, label));
  } else if (label == "P'_bary (s/s)") {
    PRIWO_ASSIGN_OR_RETURN(out.pdbary, ParseMeasured(value, label));
  } else if (label == "P''_bary (s/s^2)") {
    PRIWO_ASSIGN_OR_RETURN(out.pddbary, ParseMeasured(value, label));
  } else if (label == "P_orb (s)") {
    PRIWO_ASSIGN_OR_RETURN(out.porb, ParseOptional(value, label));
  } else if (label == "asin(i)/c (s)") {
    PRIWO_ASSIGN_OR_RETURN(out.asinibyc, ParseOptional(value, label));
  } else if (label == "eccentricity") {
    PRIWO_ASSIGN_OR_RETURN(out.eccentricity, ParseOptional(value, label));
  } else if (label == "w (rad)" || label == "w (deg)") {
    PRIWO_ASSIGN_OR_RETURN(out.w, ParseOptional(value, label));
  } else if (label == "T_peri") {
    PRIWO_ASSIGN_OR_RETURN(out.tperi, ParseOptional(value, label));
  } else {
    return InvalidArgumentError("UNKNOWN KEY \"" + std::string(label) +
                                "\" IN BESTPROF FILE. ABORT.");
  }
  return OkStatus();
}

void AppendLine(std::string& out, std::string_view label,
                std::string_view value) {
  out += "# ";
  out += label;
  out += " =  ";
  out += value;
  out += '\n';
}

std::string Measure(const std::optional<Measured>& measured) {
  if (!measured.has_value()) return std::string(kNotAvailable);
  return StrFormat("%-17.15g +/- %-.3g", measured->value, measured->error);
}

std::string Plain(const std::optional<double>& value) {
  if (!value.has_value()) return std::string(kNotAvailable);
  return StrFormat("%-17.15g", *value);
}

}  // namespace

StatusOr<Bestprof> ParseBestprof(std::string_view text) {
  Bestprof out;
  bool in_profile = false;
  for (std::string_view line : SplitLines(text)) {
    if (in_profile) {
      if (Trim(line).empty()) continue;
      const std::vector<std::string_view> fields = SplitWhitespace(line);
      if (fields.size() != 2) {
        return InvalidArgumentError(
            "INVALID PROFILE LINE IN BESTPROF FILE: \"" + std::string(line) +
            "\". ABORT.");
      }
      PRIWO_ASSIGN_OR_RETURN(const std::int64_t index,
                             ParseInt(fields[0], "profile bin"));
      if (std::cmp_not_equal(index, out.profile.size())) {
        return InvalidArgumentError(
            "PROFILE BINS OUT OF ORDER IN BESTPROF FILE. ABORT.");
      }
      PRIWO_ASSIGN_OR_RETURN(const double value,
                             ParseDouble(fields[1], "profile value"));
      out.profile.push_back(value);
    } else if (line.starts_with("##")) {
      in_profile = true;
    } else if (line.starts_with('#')) {
      PRIWO_ASSIGN_OR_RETURN(const HeaderLine header, SplitHeaderLine(line));
      PRIWO_RETURN_IF_ERROR(ParseField(header, out));
    } else if (!Trim(line).empty()) {
      return InvalidArgumentError("INVALID LINE IN BESTPROF FILE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
  }
  if (!in_profile) {
    return DataLossError("NO PROFILE IN BESTPROF FILE. ABORT.");
  }
  return out;
}

StatusOr<std::string> FormatBestprof(const Bestprof& in) {
  if (std::cmp_not_equal(in.nbins, in.profile.size())) {
    return InvalidArgumentError(
        "PROFILE HAS " + std::to_string(in.profile.size()) +
        " BINS, BUT NBINS IS " + std::to_string(in.nbins) + ". ABORT.");
  }
  std::string out;
  AppendLine(out, "Input file      ", in.filename);
  AppendLine(out, "Candidate       ", in.candidate);
  AppendLine(out, "Telescope       ", in.telescope);
  AppendLine(out, "Epoch_topo      ",
             in.tepoch ? FormatMjd(*in.tepoch, 12) : kNotAvailable);
  if (in.bepoch) {
    AppendLine(out, "Epoch_bary (MJD)", FormatMjd(*in.bepoch, 12));
  } else {
    AppendLine(out, "Epoch_bary      ", kNotAvailable);
  }
  AppendLine(out, "T_sample        ", StrFormat("%.6g", in.tsamp));
  AppendLine(out, "Data Folded     ", StrFormat("%" PRId64, in.nsamp));
  AppendLine(out, "Data Avg        ", StrFormat("%-17.15g", in.datamean));
  AppendLine(out, "Data StdDev     ", StrFormat("%-17.15g", in.datastdv));
  AppendLine(out, "Profile Bins    ", StrFormat("%" PRId64, in.nbins));
  AppendLine(out, "Profile Avg     ", StrFormat("%-17.15g", in.profmean));
  AppendLine(out, "Profile StdDev  ", StrFormat("%-17.15g", in.profstdv));
  AppendLine(out, "Reduced chi-sqr ", StrFormat("%.3f", in.redchisqr));
  out += StrFormat("# Prob(Noise)      <  %.3g   (~%.1f sigma)\n", in.prob,
                   in.sigma);
  if (in.dm) AppendLine(out, "Best DM         ", StrFormat("%.3f", *in.dm));
  AppendLine(out, "P_topo (ms)     ", Measure(in.ptopo));
  AppendLine(out, "P'_topo (s/s)   ", Measure(in.pdtopo));
  AppendLine(out, "P''_topo (s/s^2)", Measure(in.pddtopo));
  AppendLine(out, "P_bary (ms)     ", Measure(in.pbary));
  AppendLine(out, "P'_bary (s/s)   ", Measure(in.pdbary));
  AppendLine(out, "P''_bary (s/s^2)", Measure(in.pddbary));
  AppendLine(out, "P_orb (s)       ", Plain(in.porb));
  AppendLine(out, "asin(i)/c (s)   ", Plain(in.asinibyc));
  AppendLine(out, "eccentricity    ", Plain(in.eccentricity));
  // PRESTO labels w in degrees when it is set, and in radians when not.
  AppendLine(out, in.w ? "w (deg)         " : "w (rad)         ", Plain(in.w));
  AppendLine(out, "T_peri          ",
             in.tperi ? StrFormat("%-.12f", *in.tperi) : kNotAvailable);
  out += kRule;
  out += '\n';
  for (std::size_t i = 0; i < in.profile.size(); ++i) {
    out += StrFormat("%4zu  %.7g\n", i, in.profile[i]);
  }
  return out;
}

StatusOr<Bestprof> ReadBestprof(const std::filesystem::path& path) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, ReadWholeFile(path));
  return ParseBestprof(text);
}

Status WriteBestprof(const std::filesystem::path& path,
                     const Bestprof& bestprof) {
  PRIWO_ASSIGN_OR_RETURN(const std::string text, FormatBestprof(bestprof));
  return WriteWholeFile(path, text);
}

}  // namespace priwo::presto
