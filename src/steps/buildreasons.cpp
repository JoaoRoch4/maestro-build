// SPDX-License-Identifier: BSD-3-Clause

#include "buildreasons.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// The counters of `ccache --print-stats` that count here, and where each goes.
struct Counter {
  std::string_view name;
  std::int64_t CcacheStats::* field;
};
constexpr auto kCounters = std::to_array<Counter>({
    {.name = "direct_cache_hit", .field = &CcacheStats::hits},
    {.name = "preprocessed_cache_hit", .field = &CcacheStats::hits},
    {.name = "cache_miss", .field = &CcacheStats::misses},
    {.name = "could_not_use_precompiled_header",
     .field = &CcacheStats::uncacheable},
    {.name = "cleanups_performed", .field = &CcacheStats::cleanups},
    {.name = "cache_size_kibibyte", .field = &CcacheStats::kibibytes},
    {.name = "max_cache_size_kibibyte", .field = &CcacheStats::max_kibibytes},
});

// How ninja words a reason: what comes after `mark` names it, up to `end`
// (the two dates), and `why` says it here. A command line's names the output,
// one per step, so those share a line.
struct Wording {
  std::string_view mark;
  std::string_view end;
  std::string_view why;
  bool named;
};
constexpr auto kWordings = std::to_array<Wording>({
    {.mark = "older than most recent input ",
     .end = " (",
     .why = "changed",
     .named = true},
    {.mark = "command line changed for ",
     .end = {},
     .why = "a command line changed (a flag, a path or a define)",
     .named = false},
    {.mark = "deps for ",
     .end = {},
     .why = "no record of the headers they read",
     .named = false},
    {.mark = "doesn't exist",
     .end = {},
     .why = "an output that isn't there (new, or a step of every build)",
     .named = false},
    {.mark = "is missing",
     .end = {},
     .why = "an output that isn't there (new, or a step of every build)",
     .named = false},
});

constexpr std::string_view kExplain = "ninja explain: ";

template <typename Each>
void each_line(std::string_view text, Each each) {
  for (const auto line : std::views::split(text, '\n')) {
    each(std::string_view(line.begin(), line.end()));
  }
}

double gigabytes(std::int64_t kibibytes) {
  return static_cast<double>(kibibytes) * 1024 / 1e9;
}

}  // namespace

std::optional<CcacheStats> ccache_stats(std::string_view answer) {
  CcacheStats stats;
  bool any = false;
  each_line(answer, [&](std::string_view line) {
    const std::size_t tab = line.find('\t');
    if (tab == std::string_view::npos) return;
    const auto counter =
        std::ranges::find(kCounters, line.substr(0, tab), &Counter::name);
    if (counter == kCounters.end()) return;
    const std::string_view digits = line.substr(tab + 1);
    std::int64_t value = 0;
    if (std::from_chars(digits.data(), digits.data() + digits.size(), value)
            .ec != std::errc()) {
      return;
    }
    stats.*(counter->field) += value;
    any = true;
  });
  if (!any) return std::nullopt;
  return stats;
}

std::string ccache_line(const CcacheStats& before, const CcacheStats& after) {
  const std::int64_t hits = after.hits - before.hits;
  const std::int64_t misses = after.misses - before.misses;
  const std::int64_t refused = after.uncacheable - before.uncacheable;
  std::string line =
      hits + misses + refused == 0
          ? std::string("ccache: nothing compiled")
          : std::format(
                "ccache: {} of {} compiles were kept from before, {} "
                "compiled now",
                hits, hits + misses + refused, misses + refused);
  if (refused > 0) {
    line += std::format(", {} of them past ccache (it could not use the PCH)",
                        refused);
  }
  line +=
      std::format("; it holds {:.1f} of {:.1f} GB", gigabytes(after.kibibytes),
                  gigabytes(after.max_kibibytes));
  // Full, it drops the oldest: what a build of another variant made.
  if (after.cleanups > before.cleanups) {
    line += ", full: it dropped old entries (ccache -M 15G makes room)";
  }
  return line;
}

std::vector<Reason> build_reasons(std::string_view answer) {
  std::map<std::string, int> steps;
  each_line(answer, [&](std::string_view line) {
    if (!line.starts_with(kExplain)) return;
    for (const Wording& wording : kWordings) {
      const std::size_t at = line.find(wording.mark);
      if (at == std::string_view::npos) continue;
      std::string what(wording.why);
      if (wording.named) {
        std::string_view name = line.substr(at + wording.mark.size());
        name = name.substr(0, name.find(wording.end));
        what = std::format("{} {}", name, wording.why);
      }
      ++steps[what];
      return;
    }
  });
  std::vector<Reason> reasons;
  reasons.reserve(steps.size());
  for (const auto& [what, count] : steps) {
    reasons.push_back({.what = what, .steps = count});
  }
  std::ranges::stable_sort(reasons, std::ranges::greater{}, &Reason::steps);
  return reasons;
}

BuildReasons::BuildReasons(Runner& runner, fs::path build_dir,
                           bool through_native)
    : runner_(runner),
      build_dir_(std::move(build_dir)),
      through_native_(through_native) {}

std::optional<std::string> BuildReasons::ask(std::vector<std::string> argv) {
  if (through_native_) argv.insert(argv.begin(), "native");
  auto answer = runner_.capture(argv);
  if (!answer || !answer->ok()) return std::nullopt;
  return std::move(answer->out);
}

void BuildReasons::before(std::ostream& out) {
  if (const auto stats = ask({"ccache", "--print-stats"})) {
    stats_ = ccache_stats(*stats);
  }
  // ninja explains on stderr.
  const auto answer =
      ask({"sh", "-c", R"(exec ninja -C "$0" -n -d explain 2>&1)",
           build_dir_.string()});
  if (!answer) return;
  const std::vector<Reason> reasons = build_reasons(*answer);
  if (reasons.empty()) return;
  out << "\nwhat this build makes again, and why:\n";
  for (const Reason& reason : reasons | std::views::take(kShown)) {
    out << std::format("  {:4} step(s): {}\n", reason.steps, reason.what);
  }
  if (reasons.size() > kShown) {
    out << std::format("  and {} other reason(s)\n", reasons.size() - kShown);
  }
  out << std::flush;
}

void BuildReasons::after(std::ostream& out) {
  if (!stats_) return;
  const auto answer = ask({"ccache", "--print-stats"});
  if (!answer) return;
  if (const auto now = ccache_stats(*answer)) {
    out << "\n" << ccache_line(*stats_, *now) << "\n" << std::flush;
  }
}

}  // namespace maestro
