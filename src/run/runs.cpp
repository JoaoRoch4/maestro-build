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
  std::optional<Going> run = going(cmdline_of);
  if (!run) return std::nullopt;
  return std::move(run->log);
}

std::optional<Runs::Going> Runs::going(CmdlineOf cmdline_of) const {
  for (const fs::path& pid_file : files(".pid")) {
    const std::optional<pid_t> pid = read_pid(pid_file);
    if (!pid) continue;
    const std::string cmdline = cmdline_of(*pid);
    if (!is_worker(cmdline)) continue;
    std::error_code error;
    const fs::file_time_type started = fs::last_write_time(pid_file, error);
    fs::path log = pid_file;
    log.replace_extension(".log");
    return Going{.log = std::move(log),
                 .worker = *pid,
                 .words = worker_words(cmdline),
                 .started = error ? fs::file_time_type::clock::now() : started};
  }
  return std::nullopt;
}

std::vector<std::string> Runs::worker_words(std::string_view cmdline) {
  std::vector<std::string> args;
  while (!cmdline.empty()) {
    const auto end = cmdline.find('\0');
    args.emplace_back(cmdline.substr(0, end));
    if (end == std::string_view::npos) break;
    cmdline.remove_prefix(end + 1);
  }
  // `[native] <maestro> step worker <words…> --native-rerun --run-log <log>`
  // (Front::worker_command()).
  const auto step = std::ranges::adjacent_find(
      args, [](const std::string& a, const std::string& b) {
        return a == "step" && b == "worker";
      });
  if (step == args.end()) return {};
  const auto first = step + 2;
  const auto mark = std::ranges::find(first, args.end(), kWorkerMark);
  if (mark == args.end()) return {};
  return {first, mark};
}

int Runs::ended_with(std::string_view log_text) {
  // The last line with something on it.
  const auto last = log_text.find_last_not_of(kSpaces);
  if (last == std::string_view::npos) return 1;
  log_text = log_text.substr(0, last + 1);
  const auto start = log_text.find_last_of('\n');
  const std::string_view line =
      start == std::string_view::npos ? log_text : log_text.substr(start + 1);
  struct Ending {
    std::string_view starts;
    int code;
  };
  static constexpr auto kEndings = std::to_array<Ending>({
      {"Done in ", 0},
      {"maestro: interrupted", 130},
  });
  const auto found = std::ranges::find_if(
      kEndings, [line](const Ending& it) { return line.starts_with(it.starts); });
  return found == kEndings.end() ? 1 : found->code;
}

int Runs::ended_with(const fs::path& log) {
  constexpr std::streamoff kTail = 4096;
  std::ifstream in(log, std::ios::binary | std::ios::ate);
  if (!in) return 1;
  const std::streamoff size = in.tellg();
  in.seekg(std::max<std::streamoff>(0, size - kTail));
  const std::string tail{std::istreambuf_iterator<char>(in),
                         std::istreambuf_iterator<char>()};
  return ended_with(std::string_view(tail));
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
