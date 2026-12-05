// SPDX-License-Identifier: BSD-3-Clause

#include "codeindexstep.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// What summary() reads of codeindex's IndexReport (the rest is ignored).
struct Report {
  int units = 0;
  int reparsed = 0;
  double seconds = 0;
  std::vector<std::string> errors;
};

constexpr int kInterrupted = 130;

// The last line of out that looks like a JSON object.
std::string_view last_object(std::string_view out) {
  std::string_view found;
  for (auto part : std::views::split(out, '\n')) {
    std::string_view line(part.begin(), part.end());
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
      line.remove_suffix(1);
    }
    if (line.starts_with('{') && line.ends_with('}')) found = line;
  }
  return found;
}

// The last non-empty line of out, for a failure's message.
std::string_view last_line(std::string_view out) {
  std::string_view found;
  for (auto part : std::views::split(out, '\n')) {
    std::string_view line(part.begin(), part.end());
    if (!line.empty()) found = line;
  }
  return found;
}

}  // namespace

CodeIndexStep::CodeIndexStep(Runner& runner, fs::path project, bool on_pc)
    : runner_(runner), project_(std::move(project)), on_pc_(on_pc) {}

fs::path CodeIndexStep::binary() const {
  return project_ / (on_pc_ ? kPcBinary : kPhoneBinary);
}

std::optional<std::string> CodeIndexStep::skip_reason(
    const Target& target) const {
  if (!target.cloud.empty()) return "a cloud build";
  if (!target.preset.starts_with("android")) return "not an APK build";
  std::error_code error;
  if (!fs::is_regular_file(binary(), error)) {
    return std::format("codeindex not built ({})",
                       on_pc_ ? kPcBinary : kPhoneBinary);
  }
  if (!fs::is_regular_file(project_ / kDatabase, error)) {
    return "no index yet: the first one is by hand (codeindex index)";
  }
  const fs::path commands =
      project_ / target.build_dir / "clangd" / "compile_commands.json";
  if (!fs::is_regular_file(commands, error)) {
    return std::format("no {}/clangd/compile_commands.json", target.build_dir);
  }
  return std::nullopt;
}

std::string CodeIndexStep::run(const Target& target) {
  if (auto why = skip_reason(target)) {
    return std::format("codeindex: not updated: {}", *why);
  }
  const std::vector<std::string> argv = {binary().string(), "index", "--build",
                                         target.build_dir};
  auto done = runner_.capture(argv);
  if (!done) return std::format("codeindex: didn't start: {}", done.error());
  return summary(*done);
}

std::string CodeIndexStep::summary(const Captured& done) {
  if (done.code == kInterrupted) {
    return "codeindex: interrupted; the next run finishes it";
  }
  if (!done.ok()) {
    return std::format("codeindex: failed (exit {}): {}", done.code,
                       last_line(done.out));
  }
  const std::string_view json = last_object(done.out);
  auto report = rfl::json::read<Report>(std::string(json));
  if (!report) return "codeindex: done (its report didn't read)";
  std::string line =
      report->reparsed == 0
          ? std::format("codeindex: current ({} units)", report->units)
          : std::format("codeindex: {} of {} units read again in {:.1f} s",
                        report->reparsed, report->units, report->seconds);
  if (!report->errors.empty()) {
    line += std::format("; {} errors, the first: {}", report->errors.size(),
                        report->errors.front());
  }
  return line;
}

}  // namespace maestro
