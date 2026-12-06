// SPDX-License-Identifier: BSD-3-Clause

#include "kotlindaemons.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

bool has_argument(const std::vector<std::string>& argv, std::string_view arg) {
  return std::ranges::find(argv, arg) != argv.end();
}

}  // namespace

KotlinDaemons::KotlinDaemons(fs::path proc) : proc_(std::move(proc)) {}

std::vector<KotlinDaemons::Process> KotlinDaemons::processes() const {
  std::vector<Process> found;
  std::error_code error;
  for (fs::directory_iterator entry(proc_, error), end; !error && entry != end;
       entry.increment(error)) {
    const std::string name = entry->path().filename().string();
    pid_t pid = 0;
    const auto [rest, parsed] =
        std::from_chars(name.data(), name.data() + name.size(), pid);
    if (parsed != std::errc() || rest != name.data() + name.size() ||
        pid == ::getpid()) {
      continue;
    }
    // A process that ended meanwhile, or one of another user's, has none.
    std::ifstream file(entry->path() / "cmdline", std::ios::binary);
    if (!file) continue;
    const std::string bytes{std::istreambuf_iterator<char>(file), {}};
    Process process{.pid = pid, .argv = {}};
    for (const auto part : std::views::split(bytes, '\0')) {
      process.argv.emplace_back(part.begin(), part.end());
    }
    found.push_back(std::move(process));
  }
  std::ranges::sort(found, {}, &Process::pid);
  return found;
}

std::vector<pid_t> KotlinDaemons::daemons() const {
  std::vector<pid_t> pids;
  for (const Process& process : processes()) {
    if (has_argument(process.argv, kDaemon)) pids.push_back(process.pid);
  }
  return pids;
}

bool KotlinDaemons::building() const {
  return std::ranges::any_of(processes(), [](const Process& process) {
    return std::ranges::any_of(kGradleClients, [&process](std::string_view c) {
      return has_argument(process.argv, c);
    });
  });
}

int KotlinDaemons::stop_idle(const Kill& kill) const {
  if (building()) return 0;
  int stopped = 0;
  for (const pid_t pid : daemons()) {
    if (kill(pid, SIGTERM) == 0) ++stopped;
  }
  return stopped;
}

}  // namespace maestro
