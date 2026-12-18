// SPDX-License-Identifier: BSD-3-Clause

#include "runs.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kWorkerMark = "--native-rerun";
constexpr std::string_view kSpaces = " \t\r\n";

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The pid a worker wrote as it started: digits, maybe a newline.
std::optional<pid_t> read_pid(const fs::path& file) {
  const std::string text = read_file(file);
  const auto first = text.find_first_not_of(kSpaces);
  if (first == std::string::npos) return std::nullopt;
  const std::string_view digits = std::string_view(text).substr(
      first, text.find_last_not_of(kSpaces) - first + 1);
  pid_t pid = 0;
  const auto [end, error] =
      std::from_chars(digits.data(), digits.data() + digits.size(), pid);
  if (error != std::errc() || end != digits.data() + digits.size() ||
      pid <= 0) {
    return std::nullopt;
  }
  return pid;
}

}  // namespace

Runs::Runs(fs::path logs) : logs_(std::move(logs)) {}

std::vector<fs::path> Runs::files(std::string_view suffix) const {
  std::vector<std::pair<fs::file_time_type, fs::path>> found;
  std::error_code error;
  for (const fs::directory_entry& entry :
       fs::directory_iterator(logs_, error)) {
    const std::string name = entry.path().filename().string();
    if (!name.starts_with(kPrefix) || !name.ends_with(suffix)) continue;
    const fs::file_time_type changed = entry.last_write_time(error);
    if (error) continue;
    found.emplace_back(changed, entry.path());
  }
  // The newest first; the same moment by name, so the order never wavers.
  std::ranges::sort(found, [](const auto& a, const auto& b) {
    return a.first != b.first ? a.first > b.first : a.second > b.second;
  });
  std::vector<fs::path> paths;
  paths.reserve(found.size());
  for (auto& [changed, path] : found) paths.push_back(std::move(path));
  return paths;
}

std::optional<fs::path> Runs::newest_log() const {
  std::vector<fs::path> logs = files(".log");
  if (logs.empty()) return std::nullopt;
  return std::move(logs.front());
}

std::optional<fs::path> Runs::stop_newest() const {
  for (const fs::path& pid_file : files(".pid")) {
    const std::optional<pid_t> pid = read_pid(pid_file);
    if (!pid || !stop_worker(*pid)) continue;
    fs::path log = pid_file;
    log.replace_extension(".log");
    return log;
  }
  return std::nullopt;
}

std::string Runs::proc_cmdline(pid_t pid) {
  return read_file(fs::path("/proc") / std::to_string(pid) / "cmdline");
}

std::optional<fs::path> Runs::running(CmdlineOf cmdline_of) const {
  for (const fs::path& pid_file : files(".pid")) {
    const std::optional<pid_t> pid = read_pid(pid_file);
    if (!pid || !is_worker(cmdline_of(*pid))) continue;
    fs::path log = pid_file;
    log.replace_extension(".log");
    return log;
  }
  return std::nullopt;
}

bool Runs::is_worker(std::string_view cmdline) {
  while (!cmdline.empty()) {
    const auto end = cmdline.find('\0');
    if (cmdline.substr(0, end) == kWorkerMark) return true;
    if (end == std::string_view::npos) break;
    cmdline.remove_prefix(end + 1);
  }
  return false;
}

bool Runs::stop_worker(pid_t pid) {
  if (pid <= 0) return false;
  const fs::path cmdline = fs::path("/proc") / std::to_string(pid) / "cmdline";
  if (!is_worker(read_file(cmdline))) return false;
  return killpg(pid, SIGTERM) == 0;
}

}  // namespace maestro
