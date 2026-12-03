// SPDX-License-Identifier: BSD-3-Clause

#include "process.h"

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <optional>
#include <string_view>
#include <vector>

extern char** environ;

namespace maestro {

namespace {

// SIGINT and SIGQUIT ignored while it lives, as they were before after.
class IgnoreInterrupts {
 public:
  IgnoreInterrupts() {
    struct sigaction ignore{};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    sigaction(SIGINT, &ignore, &interrupt_);
    sigaction(SIGQUIT, &ignore, &quit_);
  }
  ~IgnoreInterrupts() {
    sigaction(SIGINT, &interrupt_, nullptr);
    sigaction(SIGQUIT, &quit_, nullptr);
  }
  IgnoreInterrupts(const IgnoreInterrupts&) = delete;
  IgnoreInterrupts& operator=(const IgnoreInterrupts&) = delete;

 private:
  struct sigaction interrupt_{};
  struct sigaction quit_{};
};

// program as exec would find it: as it is with a slash, else the first
// executable of that name in the PATH. Bionic's posix_spawnp doesn't fail on
// a missing program: its child exits 127, and nothing says why.
std::optional<std::string> find_program(const std::string& program) {
  if (program.contains('/')) return program;
  const char* path = std::getenv("PATH");
  std::string_view dirs = path == nullptr ? "" : path;
  while (true) {
    const auto colon = dirs.find(':');
    const std::string_view dir = dirs.substr(0, colon);
    const std::filesystem::path candidate =
        std::filesystem::path(dir.empty() ? "." : dir) / program;
    std::error_code error;
    if (std::filesystem::is_regular_file(candidate, error) &&
        access(candidate.c_str(), X_OK) == 0) {
      return candidate.string();
    }
    if (colon == std::string_view::npos) return std::nullopt;
    dirs.remove_prefix(colon + 1);
  }
}

}  // namespace

std::expected<int, std::string> run_foreground(
    std::span<const std::string> argv) {
  if (argv.empty()) return std::unexpected("nothing to run");
  const std::optional<std::string> program = find_program(argv.front());
  if (!program) {
    return std::unexpected(
        std::format("can't run {}: not found in the PATH", argv.front()));
  }
  std::vector<char*> pointers;
  pointers.reserve(argv.size() + 1);
  for (const std::string& arg : argv) {
    pointers.push_back(const_cast<char*>(arg.c_str()));
  }
  pointers.push_back(nullptr);

  // The child gets Ctrl+C's default back: ignored signals stay ignored
  // across exec.
  posix_spawnattr_t attributes;
  posix_spawnattr_init(&attributes);
  sigset_t defaults;
  sigemptyset(&defaults);
  sigaddset(&defaults, SIGINT);
  sigaddset(&defaults, SIGQUIT);
  posix_spawnattr_setsigdefault(&attributes, &defaults);
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGDEF);

  IgnoreInterrupts ignore;
  pid_t pid = 0;
  const int started = posix_spawn(&pid, program->c_str(), nullptr, &attributes,
                                  pointers.data(), environ);
  posix_spawnattr_destroy(&attributes);
  if (started != 0) {
    return std::unexpected(
        std::format("can't run {}: {}", argv.front(), std::strerror(started)));
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) {
      return std::unexpected(std::format("waiting for {}: {}", argv.front(),
                                         std::strerror(errno)));
    }
  }
  if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
  return WEXITSTATUS(status);
}

}  // namespace maestro
