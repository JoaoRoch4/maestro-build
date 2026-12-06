// SPDX-License-Identifier: BSD-3-Clause

#include "process.h"

#include <PCH.h>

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

// argv as exec wants it: pointers to its strings, then a null.
std::vector<char*> pointers_of(std::span<const std::string> argv) {
  std::vector<char*> pointers;
  pointers.reserve(argv.size() + 1);
  for (const std::string& arg : argv) {
    pointers.push_back(const_cast<char*>(arg.c_str()));
  }
  pointers.push_back(nullptr);
  return pointers;
}

// Starts argv, its file actions applied; its pid, or why it couldn't start.
// The child gets Ctrl+C's default back: ignored signals stay ignored across
// exec.
std::expected<pid_t, std::string> spawn(
    std::span<const std::string> argv,
    const posix_spawn_file_actions_t* actions) {
  if (argv.empty()) return std::unexpected("nothing to run");
  const std::optional<std::string> program = find_program(argv.front());
  if (!program) {
    return std::unexpected(
        std::format("can't run {}: not found in the PATH", argv.front()));
  }
  std::vector<char*> pointers = pointers_of(argv);
  posix_spawnattr_t attributes;
  posix_spawnattr_init(&attributes);
  sigset_t defaults;
  sigemptyset(&defaults);
  sigaddset(&defaults, SIGINT);
  sigaddset(&defaults, SIGQUIT);
  posix_spawnattr_setsigdefault(&attributes, &defaults);
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGDEF);
  pid_t pid = 0;
  const int started = posix_spawn(&pid, program->c_str(), actions, &attributes,
                                  pointers.data(), environ);
  posix_spawnattr_destroy(&attributes);
  if (started != 0) {
    return std::unexpected(
        std::format("can't run {}: {}", argv.front(), std::strerror(started)));
  }
  return pid;
}

// Its exit code, or 128 plus the signal that ended it.
std::expected<int, std::string> wait_for(pid_t pid, std::string_view name) {
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) {
      return std::unexpected(
          std::format("waiting for {}: {}", name, std::strerror(errno)));
    }
  }
  if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
  return WEXITSTATUS(status);
}

}  // namespace

std::expected<int, std::string> run_foreground(
    std::span<const std::string> argv) {
  IgnoreInterrupts ignore;
  auto pid = spawn(argv, nullptr);
  if (!pid) return std::unexpected(pid.error());
  return wait_for(*pid, argv.front());
}

std::expected<Captured, std::string> run_captured(
    std::span<const std::string> argv) {
  std::array<int, 2> pipe_ends{};
  if (pipe(pipe_ends.data()) != 0) {
    return std::unexpected(std::format("pipe: {}", std::strerror(errno)));
  }
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null",
                                   O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, pipe_ends[1], STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&actions, pipe_ends[1], STDERR_FILENO);
  posix_spawn_file_actions_addclose(&actions, pipe_ends[0]);
  posix_spawn_file_actions_addclose(&actions, pipe_ends[1]);
  auto pid = spawn(argv, &actions);
  posix_spawn_file_actions_destroy(&actions);
  close(pipe_ends[1]);
  if (!pid) {
    close(pipe_ends[0]);
    return std::unexpected(pid.error());
  }
  std::string out;
  std::array<char, 4096> buffer{};
  while (true) {
    const ssize_t got = read(pipe_ends[0], buffer.data(), buffer.size());
    if (got > 0) {
      out.append(buffer.data(), static_cast<std::size_t>(got));
    } else if (got == 0 || errno != EINTR) {
      break;
    }
  }
  close(pipe_ends[0]);
  auto code = wait_for(*pid, argv.front());
  if (!code) return std::unexpected(code.error());
  return Captured{.code = *code, .out = utf8::replace_invalid(out)};
}

std::expected<int, std::string> run_lines(
    std::span<const std::string> argv,
    const std::function<void(std::string_view)>& on_line, bool with_stderr) {
  IgnoreInterrupts ignore;
  std::array<int, 2> pipe_ends{};
  if (pipe(pipe_ends.data()) != 0) {
    return std::unexpected(std::format("pipe: {}", std::strerror(errno)));
  }
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, pipe_ends[1], STDOUT_FILENO);
  if (with_stderr) {
    posix_spawn_file_actions_adddup2(&actions, pipe_ends[1], STDERR_FILENO);
  }
  posix_spawn_file_actions_addclose(&actions, pipe_ends[0]);
  posix_spawn_file_actions_addclose(&actions, pipe_ends[1]);
  auto pid = spawn(argv, &actions);
  posix_spawn_file_actions_destroy(&actions);
  close(pipe_ends[1]);
  if (!pid) {
    close(pipe_ends[0]);
    return std::unexpected(pid.error());
  }
  std::string pending;
  std::array<char, 4096> buffer{};
  while (true) {
    const ssize_t got = read(pipe_ends[0], buffer.data(), buffer.size());
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    pending.append(buffer.data(), static_cast<std::size_t>(got));
    std::size_t start = 0;
    for (std::size_t end = pending.find('\n'); end != std::string::npos;
         end = pending.find('\n', start)) {
      on_line(std::string_view(pending).substr(start, end + 1 - start));
      start = end + 1;
    }
    pending.erase(0, start);
  }
  close(pipe_ends[0]);
  if (!pending.empty()) on_line(pending);
  return wait_for(*pid, argv.front());
}

std::expected<pid_t, std::string> start_detached(
    std::span<const std::string> argv) {
  if (argv.empty()) return std::unexpected("nothing to run");
  const std::optional<std::string> program = find_program(argv.front());
  if (!program) {
    return std::unexpected(
        std::format("can't run {}: not found in the PATH", argv.front()));
  }
  std::vector<char*> pointers = pointers_of(argv);
  // A pipe closed on exec tells the parent whether exec worked: an errno
  // comes through it only when it didn't.
  std::array<int, 2> report{};
  if (pipe2(report.data(), O_CLOEXEC) != 0) {
    return std::unexpected(std::format("pipe: {}", std::strerror(errno)));
  }
  const pid_t pid = fork();
  if (pid < 0) {
    const int error = errno;
    close(report[0]);
    close(report[1]);
    return std::unexpected(
        std::format("can't run {}: {}", argv.front(), std::strerror(error)));
  }
  if (pid == 0) {
    // The child: only async-signal-safe calls until exec.
    close(report[0]);
    setsid();
    const int null = open("/dev/null", O_RDWR);
    if (null >= 0) {
      dup2(null, STDIN_FILENO);
      dup2(null, STDOUT_FILENO);
      dup2(null, STDERR_FILENO);
      if (null > STDERR_FILENO) close(null);
    }
    struct sigaction initial{};
    initial.sa_handler = SIG_DFL;
    sigemptyset(&initial.sa_mask);
    sigaction(SIGINT, &initial, nullptr);
    sigaction(SIGQUIT, &initial, nullptr);
    execve(program->c_str(), pointers.data(), environ);
    const int error = errno;
    (void)write(report[1], &error, sizeof error);
    _exit(127);
  }
  close(report[1]);
  int error = 0;
  ssize_t got = 0;
  do {
    got = read(report[0], &error, sizeof error);
  } while (got < 0 && errno == EINTR);
  close(report[0]);
  if (got == static_cast<ssize_t>(sizeof error)) {
    waitpid(pid, nullptr, 0);
    return std::unexpected(
        std::format("can't run {}: {}", argv.front(), std::strerror(error)));
  }
  return pid;
}

std::optional<int> exit_code_of(pid_t pid) {
  int status = 0;
  pid_t done = 0;
  do {
    done = waitpid(pid, &status, WNOHANG);
  } while (done < 0 && errno == EINTR);
  // Gone (not a child, or reaped already): nothing more to wait for.
  if (done < 0) return 127;
  if (done == 0) return std::nullopt;
  if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
  return WEXITSTATUS(status);
}

std::expected<int, std::string> SystemRunner::run(
    const std::vector<std::string>& argv) {
  return run_foreground(argv);
}

std::expected<Captured, std::string> SystemRunner::capture(
    const std::vector<std::string>& argv) {
  return run_captured(argv);
}

void SystemRunner::sleep(int seconds) {
  std::this_thread::sleep_for(std::chrono::seconds(seconds));
}

}  // namespace maestro
