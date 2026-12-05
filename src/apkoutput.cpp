// SPDX-License-Identifier: BSD-3-Clause

#include "apkoutput.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// Where Ninja's APK step starts (Qt's custom command), and any other step:
// the APK's runs alone (Ninja's console pool), so what lies between is its.
const std::regex kApkStep(R"(^\[\d+/\d+\] Creating APK for )");
const std::regex kNinjaStep(R"(^\[\d+/\d+\] )");

// What the screen shows of Gradle at info level: what it shows at its
// default level (the tasks, the result, the daemon), androiddeployqt's own
// lines, and every warning and error; the rest only in the file.
const std::regex kScreen(
    R"(^(> Task |> Configure |BUILD |\d+ actionable tasks|FAILURE|\* What went )"
    R"(wrong|\* Try|Execution failed|Starting a Gradle Daemon|Generating )"
    R"(Android Package|  (Input file|Output directory|Application binary|)"
    R"(Android build platform|Install to device):|Android package built|)"
    R"(  -- File:|[ew]: ))"
    R"(|\b([Ww]arning|WARNING|[Ee]rror|ERROR|FAILED|Exception)\b)");

std::string stamp_of(std::chrono::system_clock::time_point when) {
  const std::time_t seconds = std::chrono::system_clock::to_time_t(when);
  std::tm local{};
  localtime_r(&seconds, &local);
  std::array<char, 32> text{};
  std::strftime(text.data(), text.size(), "%Y%m%d-%H%M%S", &local);
  return text.data();
}

bool blank(std::string_view line) {
  return std::ranges::all_of(
      line, [](unsigned char c) { return std::isspace(c) != 0; });
}

}  // namespace

ApkOutput::ApkOutput(fs::path logs, std::string_view preset,
                     std::chrono::system_clock::time_point began, bool verbose)
    : logs_(std::move(logs)), verbose_(verbose) {
  const std::string stamp = stamp_of(began);
  path_ = logs_ / std::format("gradle-{}-{}.log", preset, stamp);
  java_path_ = logs_ / std::format("java-{}-{}.log", preset, stamp);
}

ApkOutput::~ApkOutput() {
  if (file_) file_->close();
}

bool ApkOutput::show(std::string_view line) {
  const std::string text(line);
  if (std::regex_search(text, kApkStep)) {
    inside_ = true;
  } else if (inside_ && std::regex_search(text, kNinjaStep)) {
    inside_ = false;
  }
  if (!inside_) return true;
  if (!file_) {
    std::error_code error;
    fs::create_directories(logs_, error);
    file_.emplace(path_, std::ios::binary | std::ios::trunc);
  }
  *file_ << text;
  return verbose_ || blank(text) || std::regex_search(text, kScreen);
}

bool ApkOutput::close() {
  if (!file_) return false;
  file_->close();
  file_.reset();
  for (const std::string_view kind : {"gradle", "java"}) {
    std::vector<std::pair<fs::file_time_type, fs::path>> found;
    std::error_code error;
    for (fs::directory_iterator entry(logs_, error), end;
         !error && entry != end; entry.increment(error)) {
      const std::string name = entry->path().filename().string();
      if (!name.starts_with(std::string(kind) + "-") ||
          !name.ends_with(".log")) {
        continue;
      }
      std::error_code when;
      found.emplace_back(fs::last_write_time(entry->path(), when),
                         entry->path());
    }
    std::ranges::sort(found);
    const auto extra = static_cast<std::ptrdiff_t>(found.size()) - kKept;
    for (std::ptrdiff_t i = 0; i < extra; ++i) {
      std::error_code gone;
      fs::remove(found[static_cast<std::size_t>(i)].second, gone);
    }
  }
  return true;
}

void ApkOutput::tail(std::ostream& out, int lines) const {
  std::ifstream in(path_);
  if (!in) return;
  std::deque<std::string> last;
  for (std::string line; std::getline(in, line);) {
    last.push_back(std::move(line));
    if (std::ssize(last) > lines) last.pop_front();
  }
  out << std::format("\n==> {} (its last {} lines)\n", path_.string(), lines);
  for (const std::string& line : last) out << "  " << line << '\n';
}

}  // namespace maestro
