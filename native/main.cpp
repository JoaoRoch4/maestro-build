// SPDX-License-Identifier: BSD-3-Clause

// native: runs a command in native Termux, outside proot.
//
//   native <command> [args...]
//
// Natively it just execs the command. In the Fedora container it opens a
// window of the native tmux session "ibh", runs the command there from the
// same directory seen through the container's rootfs, streams its output back
// and exits with its code. A C++ port of VideoReducer's tools/native.mts: one
// thread streams the log as inotify reports writes, the main thread waits for
// the exit code, and a third takes Ctrl+C and closes the native window.
//
//   native --adb [port]
//
// connects Termux's adb to this phone over wireless debugging (finding the
// port through rish when none is given) and prints the device serial.
//
// In the maestro since 2026-12-12 (the user, after formatting Termux and
// finding it in a backup: "coloca o native no repo do maestro e ate da uma
// melhorada pq o script é antigo"). What changed from the backup: the
// container's root comes from the configure (NATIVE_ROOTFS), a job whose
// native window dies without an exit code (Termux killed, the window closed
// by hand) ends with an error instead of waiting forever, a bad port is
// refused instead of becoming 0, a job script that can't be written is an
// error, and the words (--adb, --help) are a table.

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/inotify.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "native_run.h"

namespace {

namespace native = maestro::native;
using native::kPrefix;
using native::kSession;

// How long a thread sleeps between checks when inotify stays quiet.
constexpr int kPollMs = 250;
// How often the wait for the exit code asks tmux whether the job's window
// still exists (each call costs about 340 ms under proot).
constexpr auto kWindowCheck = std::chrono::seconds(5);

struct ProcessResult {
  int status;
  std::string output;
};

// Runs argv (argv[0] searched in PATH) and returns its exit status with what it
// printed: stdout and stderr, or only stderr when keep_stdout is false (stdout
// then goes to /dev/null).
ProcessResult run_process(std::vector<std::string> argv, bool keep_stdout) {
  std::vector<char*> cargv;
  for (std::string& a : argv) cargv.push_back(a.data());
  cargv.push_back(nullptr);

  int out_pipe[2];
  if (pipe2(out_pipe, O_CLOEXEC) != 0) return {127, std::strerror(errno)};
  const pid_t pid = fork();
  if (pid < 0) return {127, std::strerror(errno)};
  if (pid == 0) {
    // run_natively's threads run with signals blocked and SIGPIPE ignored; the
    // child gets the defaults back.
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    signal(SIGPIPE, SIG_DFL);
    if (keep_stdout) {
      dup2(out_pipe[1], STDOUT_FILENO);
    } else {
      const int null = open("/dev/null", O_WRONLY);
      dup2(null, STDOUT_FILENO);
    }
    dup2(out_pipe[1], STDERR_FILENO);
    execvp(cargv[0], cargv.data());
    _exit(127);
  }
  close(out_pipe[1]);
  std::string output;
  char buf[4096];
  for (ssize_t n; (n = read(out_pipe[0], buf, sizeof buf)) != 0;) {
    if (n < 0) {
      if (errno == EINTR) continue;
      break;
    }
    output.append(buf, static_cast<size_t>(n));
  }
  close(out_pipe[0]);
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  return {WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status),
          output};
}

// Runs tmux against the native server's socket. Its stdout is dropped and its
// stderr returned, as native.mts did.
ProcessResult run_tmux(const std::string& sock,
                       const std::vector<std::string>& args) {
  std::vector<std::string> argv = {std::string(kPrefix) + "/bin/tmux", "-S",
                                   sock};
  argv.insert(argv.end(), args.begin(), args.end());
  return run_process(std::move(argv), false);
}

[[nodiscard]] bool write_file(const std::string& path,
                              const std::string& text) {
  std::ofstream out(path, std::ios::binary);
  out << text;
  out.close();
  return static_cast<bool>(out);
}

std::string read_file(const std::string& path) {
  std::ostringstream out;
  out << std::ifstream(path, std::ios::binary).rdbuf();
  return out.str();
}

void remove_job(const std::string& base) {
  for (const char* ext : {".sh", ".log", ".done", ".tmp"}) {
    std::error_code ec;
    std::filesystem::remove(base + ext, ec);
  }
}

bool write_all(int fd, const char* data, size_t size) {
  while (size > 0) {
    const ssize_t n = write(fd, data, size);
    if (n < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    data += n;
    size -= static_cast<size_t>(n);
  }
  return true;
}

// Discards whatever inotify queued; the events only mean "look again".
void drain_inotify(int fd) {
  alignas(inotify_event) char buf[4096];
  while (read(fd, buf, sizeof buf) > 0) {
  }
}

// Copies the log to stdout as it grows (or appends it to capture, when given),
// until stop is requested and the last bytes are out. wake_fd becomes readable
// when stop is requested.
void stream_log(std::stop_token stop, const std::string& log_path, int wake_fd,
                std::string* capture) {
  const int log = open(log_path.c_str(), O_RDONLY | O_CLOEXEC);
  if (log < 0) return;
  const int watch = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
  if (watch >= 0) {
    inotify_add_watch(watch, log_path.c_str(), IN_MODIFY | IN_CLOSE_WRITE);
  }
  bool stdout_open = true;
  auto drain = [&] {
    char buf[1 << 16];
    for (ssize_t n; (n = read(log, buf, sizeof buf)) > 0;) {
      if (capture) {
        capture->append(buf, static_cast<size_t>(n));
        continue;
      }
      // Once stdout is gone (native ... | head), keep reading but drop it.
      if (stdout_open) {
        stdout_open = write_all(STDOUT_FILENO, buf, static_cast<size_t>(n));
      }
    }
  };
  while (!stop.stop_requested()) {
    drain();
    pollfd fds[] = {{watch, POLLIN, 0}, {wake_fd, POLLIN, 0}};
    if (poll(fds, 2, kPollMs) > 0 && (fds[0].revents & POLLIN)) {
      drain_inotify(watch);
    }
  }
  drain();
  if (watch >= 0) close(watch);
  close(log);
}

// Whether the job's window is still in the native session.
bool window_alive(const std::string& sock, const std::string& window) {
  const ProcessResult listed = run_process(
      {std::string(kPrefix) + "/bin/tmux", "-S", sock, "list-windows", "-t",
       std::string(kSession), "-F", "#{window_name}"},
      true);
  return listed.status == 0 && native::window_listed(listed.output, window);
}

// Blocks until the job's .done file exists; false when the job's window
// went away without writing it (before, native waited for it forever).
[[nodiscard]] bool wait_for_done(const std::string& jobs,
                                 const std::string& done_path,
                                 const std::string& sock,
                                 const std::string& window) {
  const int watch = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
  if (watch >= 0) {
    inotify_add_watch(watch, jobs.c_str(), IN_MOVED_TO | IN_CLOSE_WRITE);
  }
  std::error_code ec;
  auto next_check = std::chrono::steady_clock::now() + kWindowCheck;
  bool done = true;
  while (!std::filesystem::exists(done_path, ec)) {
    pollfd fd = {watch, POLLIN, 0};
    if (poll(&fd, 1, kPollMs) > 0) drain_inotify(watch);
    if (std::chrono::steady_clock::now() < next_check) continue;
    next_check = std::chrono::steady_clock::now() + kWindowCheck;
    // The window closes right after writing .done: look once more.
    if (!window_alive(sock, window) &&
        !std::filesystem::exists(done_path, ec)) {
      done = false;
      break;
    }
  }
  if (watch >= 0) close(watch);
  return done;
}

// Runs args in a window of the native session and returns its exit code. The
// output streams to stdout, or into capture when given.
int run_natively(const std::vector<std::string>& args,
                 std::string* capture = nullptr) {
  const auto sock = native::find_tmux_socket(std::string(kPrefix) + "/var/run");
  const std::string session(kSession);
  // No separate has-session check: each tmux call costs about 340 ms under
  // proot, and new-window fails the same way when the session is missing.
  if (!sock) {
    std::fprintf(stderr, "%s\n", native::kNoSession.data());
    return 1;
  }
  const std::string jobs = std::string(kPrefix) + "/tmp/native-run";
  std::error_code ec;
  std::filesystem::create_directories(jobs, ec);
  const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
  const std::string id = native::job_id(now_ms, getpid());
  const std::string base = jobs + "/" + id;
  const std::string window = "nr-" + id;
  if (!write_file(
          base + ".sh",
          native::job_script(
              native::to_native_path(std::filesystem::current_path().string()),
              args, base)) ||
      !write_file(base + ".log", "")) {
    std::fprintf(stderr, "native: can't write the job in %s\n", jobs.c_str());
    remove_job(base);
    return 1;
  }

  // Every thread starts with these blocked, so only the signal thread takes
  // them; SIGUSR1 is how the main thread wakes it at the end.
  sigset_t signals;
  sigemptyset(&signals);
  for (int sig : {SIGINT, SIGTERM, SIGHUP, SIGUSR1}) sigaddset(&signals, sig);
  sigset_t old_mask;
  pthread_sigmask(SIG_BLOCK, &signals, &old_mask);
  signal(SIGPIPE, SIG_IGN);

  // Ctrl+C here closes the native window too, which hangs up its processes.
  std::jthread signal_thread([&](std::stop_token stop) {
    for (int sig = 0; sigwait(&signals, &sig) == 0;) {
      if (sig == SIGUSR1) {
        if (stop.stop_requested()) return;
        continue;
      }
      run_tmux(sock->string(), {"kill-window", "-t", session + ":" + window});
      remove_job(base);
      _exit(128 + sig);
    }
  });
  auto stop_signal_thread = [&] {
    signal_thread.request_stop();
    pthread_kill(signal_thread.native_handle(), SIGUSR1);
    signal_thread.join();
    // Back to the caller's mask, so a later step (native --adb runs several)
    // can still be interrupted.
    pthread_sigmask(SIG_SETMASK, &old_mask, nullptr);
  };

  const ProcessResult started =
      run_tmux(sock->string(), {"new-window", "-d", "-t", session, "-n", window,
                                "bash -l " + base + ".sh"});
  if (started.status != 0) {
    std::string err = started.output;
    while (!err.empty() && (err.back() == '\n' || err.back() == ' ')) {
      err.pop_back();
    }
    std::fprintf(stderr, "%s\n",
                 native::is_no_session_error(err) ? native::kNoSession.data()
                                                  : err.c_str());
    stop_signal_thread();
    remove_job(base);
    return 1;
  }

  int wake[2];
  if (pipe2(wake, O_CLOEXEC) != 0) wake[0] = wake[1] = -1;
  std::jthread streamer(stream_log, base + ".log", wake[0], capture);
  const bool finished =
      wait_for_done(jobs, base + ".done", sock->string(), window);
  streamer.request_stop();
  if (wake[1] >= 0) write_all(wake[1], "x", 1);
  streamer.join();
  if (wake[0] >= 0) close(wake[0]);
  if (wake[1] >= 0) close(wake[1]);

  const int code =
      finished ? native::parse_exit_code(read_file(base + ".done")) : 1;
  if (!finished) {
    std::fprintf(stderr,
                 "native: the native window %s closed without an exit code\n",
                 window.c_str());
  }
  remove_job(base);
  stop_signal_thread();
  return code;
}

// Native Termux's adb with Termux's own PATH: natively directly, from the
// container through a job. Returns its exit status and output.
ProcessResult termux_adb(const std::vector<std::string>& args) {
  std::vector<std::string> cmd = {
      "env", "PATH=" + std::string(kPrefix) + "/bin:/system/bin", "adb"};
  cmd.insert(cmd.end(), args.begin(), args.end());
  if (native::is_native()) return run_process(std::move(cmd), true);
  std::string output;
  const int status = run_natively(cmd, &output);
  return {status, output};
}

// native --adb [port]: connects Termux's adb to this phone over wireless
// debugging and prints the device serial. Termux's adb key was paired once;
// only the port changes when wireless debugging restarts. Without a port, it
// is read through rish (Shizuku): adbd runs as uid 2000.
int adb_connect(const char* port_arg) {
  auto print_connected = [] {
    const auto serial =
        native::connected_serial(termux_adb({"devices"}).output);
    if (serial) std::printf("%s\n", serial->c_str());
    return serial.has_value();
  };
  if (print_connected()) return 0;

  std::vector<int> ports;
  if (port_arg) {
    const auto port = native::parse_port(port_arg);
    if (!port) {
      std::fprintf(stderr, "native --adb: %s isn't a port (1 to 65535)\n",
                   port_arg);
      return 2;
    }
    ports.push_back(*port);
  } else {
    const ProcessResult raw = run_process(
        {"timeout", "20", "rish", "-c", "cat /proc/net/tcp6 /proc/net/tcp"},
        true);
    if (raw.status != 0) {
      std::fputs(
          "native --adb: Shizuku is down; pass the port shown in Settings > "
          "Wireless debugging\n",
          stderr);
      return 1;
    }
    ports = native::adbd_ports(raw.output);
  }
  for (int port : ports) {
    termux_adb({"connect", "127.0.0.1:" + std::to_string(port)});
    if (print_connected()) return 0;
  }
  std::fputs("native --adb: no wireless debugging port answered; is it on?\n",
             stderr);
  return 1;
}

constexpr const char* kUsage =
    "usage: native <command> [args...]\n"
    "       native --adb [port]\n"
    "In the container, runs the command in native Termux (a window of the "
    "tmux\n"
    "session \"ibh\") and exits with its code; natively, just runs it.\n";

int usage(int /*argc*/, char** /*argv*/) {
  std::fputs(kUsage, stdout);
  return 0;
}

int adb(int argc, char** argv) {
  return adb_connect(argc > 2 ? argv[2] : nullptr);
}

// native's own words; anything else is a command to run.
struct Word {
  std::string_view name;
  int (*run)(int argc, char** argv);
};
constexpr auto kWords = std::to_array<Word>({
    {"--adb", adb},
    {"--help", usage},
    {"-h", usage},
});

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fputs(kUsage, stderr);
    return 2;
  }
  if (const auto* word =
          std::ranges::find(kWords, std::string_view(argv[1]), &Word::name);
      word != kWords.end()) {
    return word->run(argc, argv);
  }
  if (native::is_native()) {
    // Exec before touching any signal state: the command inherits it.
    execvp(argv[1], argv + 1);
    std::fprintf(stderr, "native: %s: %s\n", argv[1], std::strerror(errno));
    return 127;
  }
  return run_natively(std::vector<std::string>(argv + 1, argv + argc));
}
