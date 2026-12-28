// Copyright 2026 The priwo Authors

#include "priwo/presto/bestprof.hpp"

#include <algorithm>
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
// The width of the key column, after "# ".
constexpr std::size_t kKeyWidth = 17;

struct HeaderLine {
  std::string_view label;
  char separator = '=';
  std::string_view value;
};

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
  }
  return OkStatus();  // The entries keep a label that priwo does not know.
}

std::string Measure(const std::optional<Measured>& measured) {
  if (!measured.has_value()) return std::string(kNotAvailable);
  return StrFormat("%-17.15g +/- %-.3g", measured->value, measured->error);
}

std::string Plain(const std::optional<double>& value) {
  if (!value.has_value()) return std::string(kNotAvailable);
  return StrFormat("%-17.15g", *value);
}

// The entry for one header line, keyed by the label it has when its value
// is absent (so "Epoch_bary (MJD)" and "w (deg)" match their N/A forms).
struct Canonical {
  std::string_view id;
  BestprofEntry entry;
};

std::string_view CanonicalId(std::string_view key) {
  if (key == "Epoch_bary (MJD)") return "Epoch_bary";
  if (key == "w (deg)") return "w (rad)";
  return key;
}

// The header PRESTO's write_bestprof() prints for `in`.
std::vector<Canonical> CanonicalEntries(const Bestprof& in) {
  std::vector<Canonical> out;
  auto add = [&](std::string_view id, std::string_view key, std::string value,
                 char sep = '=') {
    out.push_back({id, {std::string(key), sep, std::move(value)}});
  };
  add("Input file", "Input file", in.filename);
  add("Candidate", "Candidate", in.candidate);
  add("Telescope", "Telescope", in.telescope);
  add("Epoch_topo", "Epoch_topo",
      in.tepoch ? FormatMjd(*in.tepoch, 12) : std::string(kNotAvailable));
  if (in.bepoch) {
    add("Epoch_bary", "Epoch_bary (MJD)", FormatMjd(*in.bepoch, 12));
  } else {
    add("Epoch_bary", "Epoch_bary", std::string(kNotAvailable));
  }
  add("T_sample", "T_sample", StrFormat("%.6g", in.tsamp));
  add("Data Folded", "Data Folded", StrFormat("%" PRId64, in.nsamp));
  add("Data Avg", "Data Avg", StrFormat("%-17.15g", in.datamean));
  add("Data StdDev", "Data StdDev", StrFormat("%-17.15g", in.datastdv));
  add("Profile Bins", "Profile Bins", StrFormat("%" PRId64, in.nbins));
  add("Profile Avg", "Profile Avg", StrFormat("%-17.15g", in.profmean));
  add("Profile StdDev", "Profile StdDev", StrFormat("%-17.15g", in.profstdv));
  add("Reduced chi-sqr", "Reduced chi-sqr", StrFormat("%.3f", in.redchisqr));
  add("Prob(Noise)", "Prob(Noise)",
      StrFormat("%.3g   (~%.1f sigma)", in.prob, in.sigma), '<');
  if (in.dm) add("Best DM", "Best DM", StrFormat("%.3f", *in.dm));
  add("P_topo (ms)", "P_topo (ms)", Measure(in.ptopo));
  add("P'_topo (s/s)", "P'_topo (s/s)", Measure(in.pdtopo));
  add("P''_topo (s/s^2)", "P''_topo (s/s^2)", Measure(in.pddtopo));
  add("P_bary (ms)", "P_bary (ms)", Measure(in.pbary));
  add("P'_bary (s/s)", "P'_bary (s/s)", Measure(in.pdbary));
  add("P''_bary (s/s^2)", "P''_bary (s/s^2)", Measure(in.pddbary));
  add("P_orb (s)", "P_orb (s)", Plain(in.porb));
  add("asin(i)/c (s)", "asin(i)/c (s)", Plain(in.asinibyc));
  add("eccentricity", "eccentricity", Plain(in.eccentricity));
  // PRESTO labels w in degrees when it is set, and in radians when not.
  add("w (rad)", in.w ? "w (deg)" : "w (rad)", Plain(in.w));
  add("T_peri", "T_peri",
      in.tperi ? StrFormat("%-.12f", *in.tperi) : std::string(kNotAvailable));
  return out;
}

const BestprofEntry* FindCanonical(const std::vector<Canonical>& entries,
                                   std::string_view id) {
  for (const Canonical& entry : entries) {
    if (entry.id == id) return &entry.entry;
  }
  return nullptr;
}

// Splits a "# key = value" line as Rust's priwo does: at the fixed column
// after a 17-character key, or else at the first '=' or '<'.
StatusOr<BestprofEntry> SplitEntry(std::string_view line) {
  if (!line.starts_with("# ")) {
    return InvalidArgumentError("INVALID LINE IN BESTPROF FILE: \"" +
                                std::string(line) + "\". ABORT.");
  }
  const std::string_view body = line.substr(2);
  std::size_t at = kKeyWidth;
  if (body.size() <= at || (body[at] != '=' && body[at] != '<')) {
    at = body.find_first_of("=<");
    if (at == std::string_view::npos) {
      return InvalidArgumentError("INVALID LINE IN BESTPROF FILE: \"" +
                                  std::string(line) + "\". ABORT.");
    }
  }
  std::string_view value = body.substr(at + 1);
  if (value.starts_with("  ")) {
    value.remove_prefix(2);
  } else {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
      value.remove_prefix(1);
    }
  }
  return BestprofEntry{std::string(Trim(body.substr(0, at))), body[at],
                       std::string(value)};
}

// Parses the typed values from the entries.
Status ParseTyped(Bestprof& out) {
  for (const BestprofEntry& entry : out.entries) {
    const HeaderLine line{entry.key, entry.sep, Trim(entry.value)};
    PRIWO_RETURN_IF_ERROR(ParseField(line, out));
  }
  return OkStatus();
}

Status CheckProfile(const Bestprof& bestprof) {
  if (std::cmp_equal(bestprof.nbins, bestprof.profile.size())) {
    return OkStatus();
  }
  return InvalidArgumentError(
      "PROFILE HAS " + std::to_string(bestprof.profile.size()) +
      " BINS, EXPECTED " + std::to_string(bestprof.nbins) + ". ABORT.");
}

}  // namespace

StatusOr<Bestprof> ParseBestprof(std::string_view raw_text) {
  Bestprof out;
  out.crlf = raw_text.find("\r\n") != std::string_view::npos;
  bool in_profile = false;
  for (std::string_view line : SplitLines(raw_text)) {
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
    } else {
      PRIWO_ASSIGN_OR_RETURN(BestprofEntry entry, SplitEntry(line));
      out.entries.push_back(std::move(entry));
    }
  }
  if (!in_profile) {
    return DataLossError("NO PROFILE IN BESTPROF FILE. ABORT.");
  }
  PRIWO_RETURN_IF_ERROR(ParseTyped(out));
  const bool has_nbins = std::ranges::any_of(
      out.entries,
      [](const BestprofEntry& entry) { return entry.key == "Profile Bins"; });
  if (has_nbins) PRIWO_RETURN_IF_ERROR(CheckProfile(out));
  return out;
}

StatusOr<std::string> FormatBestprof(const Bestprof& in) {
  PRIWO_RETURN_IF_ERROR(CheckProfile(in));
  for (const std::optional<Mjd>& epoch : {in.tepoch, in.bepoch}) {
    if (epoch && !IsFraction(epoch->frac)) {
      return InvalidArgumentError("EPOCH FRACTIONS MUST BE IN [0, 1). ABORT.");
    }
  }
  const std::vector<Canonical> current = CanonicalEntries(in);
  std::vector<BestprofEntry> header;
  if (in.entries.empty()) {
    for (const Canonical& entry : current) header.push_back(entry.entry);
  } else {
    // Keep each entry as written unless its typed value changed.
    Bestprof original;
    original.entries = in.entries;
    PRIWO_RETURN_IF_ERROR(ParseTyped(original));
    const std::vector<Canonical> before = CanonicalEntries(original);
    std::vector<std::string_view> seen;
    for (const BestprofEntry& entry : in.entries) {
      const std::string_view id = CanonicalId(entry.key);
      const BestprofEntry* now = FindCanonical(current, id);
      const BestprofEntry* was = FindCanonical(before, id);
      if (was == nullptr && now == nullptr) {
        header.push_back(entry);  // A key priwo does not know: kept.
        continue;
      }
      seen.push_back(id);
      if (now == nullptr) continue;  // Removed, e.g. dm set to None.
      header.push_back(was != nullptr && *was == *now ? entry : *now);
    }
    // Entries the file did not have, whose values were set since, in
    // PRESTO's order.
    for (std::size_t i = 0; i < current.size(); ++i) {
      if (std::ranges::find(seen, current[i].id) != seen.end()) {
        continue;
      }
      const BestprofEntry* was = FindCanonical(before, current[i].id);
      if (was != nullptr && *was == current[i].entry) continue;
      std::size_t at = header.size();
      for (std::size_t j = i; j-- > 0;) {
        const std::string_view previous = current[j].id;
        auto it = std::ranges::find_if(header, [&](const BestprofEntry& entry) {
          return CanonicalId(entry.key) == previous;
        });
        if (it != header.end()) {
          at = static_cast<std::size_t>(it - header.begin()) + 1;
          break;
        }
      }
      header.insert(header.begin() + static_cast<std::ptrdiff_t>(at),
                    current[i].entry);
      seen.push_back(current[i].id);
    }
  }
  std::string out;
  for (const BestprofEntry& entry : header) {
    out += StrFormat("# %-17s%c  ", entry.key.c_str(), entry.sep);
    out += entry.value;
    out += '\n';
  }
  out += kRule;
  out += '\n';
  for (std::size_t i = 0; i < in.profile.size(); ++i) {
    out += StrFormat("%4zu  %.7g\n", i, in.profile[i]);
  }
  return in.crlf ? ToCrlf(out) : out;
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
