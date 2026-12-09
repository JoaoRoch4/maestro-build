// SPDX-License-Identifier: BSD-3-Clause

#include "doxyhost.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// How long open waits for the host to answer: 50 times 100 ms.
constexpr int kDoxyAnswerTries = 50;
constexpr auto kDoxyAnswerEvery = std::chrono::milliseconds(100);
// How long close waits for the host to end: 30 times 100 ms.
constexpr int kDoxyEndTries = 30;
// A host's cmdline holds these words, in a row (NUL ends each).
constexpr std::string_view kDoxyHostMark("\0doxy\0host\0", 11);

bool doxy_answers_http(int port) {
  httplib::Client client("127.0.0.1", port);
  client.set_connection_timeout(std::chrono::milliseconds(300));
  client.set_read_timeout(std::chrono::seconds(1));
  const httplib::Result answer = client.Head("/index.html");
  return answer && answer->status == 200;
}

std::string doxy_cmdline_of(pid_t pid) {
  std::ifstream file(fs::path("/proc") / std::to_string(pid) / "cmdline",
                     std::ios::binary);
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

bool doxy_stop(pid_t pid) { return pid > 0 && ::kill(pid, SIGTERM) == 0; }

}  // namespace

DoxyHost::Hooks DoxyHost::Hooks::system() {
  return {.answers = doxy_answers_http,
          .cmdline_of = doxy_cmdline_of,
          .stop = doxy_stop};
}

DoxyHost::DoxyHost(Runner& runner, PhoneAccess access, fs::path project,
                   fs::path maestro, std::ostream& out, Hooks hooks)
    : runner_(runner),
      access_(access),
      project_(std::move(project)),
      maestro_(std::move(maestro)),
      out_(out),
      hooks_(hooks) {}

std::optional<fs::path> DoxyHost::newest_html(const fs::path& project) {
  std::optional<fs::path> newest;
  fs::file_time_type newest_time{};
  std::error_code error;
  for (const fs::directory_entry& folder :
       fs::directory_iterator(project / "build", error)) {
    const fs::path index = folder.path() / "doc" / "html" / "index.html";
    std::error_code missing;
    const fs::file_time_type written = fs::last_write_time(index, missing);
    if (missing) continue;
    if (!newest || written > newest_time) {
      newest = index.parent_path();
      newest_time = written;
    }
  }
  return newest;
}

std::string DoxyHost::url() {
  return std::format("http://127.0.0.1:{}/index.html", kPort);
}

bool DoxyHost::is_host(std::string_view cmdline) {
  // The mark starts with a NUL: the word before doxy ends there.
  return cmdline.contains(kDoxyHostMark);
}

fs::path DoxyHost::pid_file(const fs::path& project) {
  return project / "logs" / "doxy-host.pid";
}

std::optional<pid_t> DoxyHost::running() const {
  std::ifstream file(pid_file(project_));
  pid_t pid = 0;
  if (!(file >> pid) || pid <= 0) return std::nullopt;
  // A pid file left behind, its pid another process's now: not the host.
  if (!is_host(hooks_.cmdline_of(pid))) return std::nullopt;
  return pid;
}

bool DoxyHost::open() {
  if (const std::optional<pid_t> pid = running()) {
    out_ << std::format("maestro doxy: already serving {} (pid {})\n", url(),
                        *pid);
    return browse();
  }
  const std::optional<fs::path> html = newest_html(project_);
  if (!html) {
    out_ << std::format(
        "maestro doxy: no Doxygen HTML in {} yet: maestro B -d makes it\n",
        (project_ / "build").string());
    return false;
  }
  const std::expected<pid_t, std::string> started = start(*html);
  if (!started) {
    out_ << std::format("maestro doxy: {}\n", started.error());
    return false;
  }
  out_ << std::format(
      "maestro doxy: serving {} on {} (pid {}); maestro doxy close stops "
      "it\n",
      html->string(), url(), *started);
  return browse();
}

bool DoxyHost::close() {
  std::error_code error;
  const std::optional<pid_t> pid = running();
  if (!pid) {
    fs::remove(pid_file(project_), error);
    out_ << "maestro doxy: no host running\n";
    return true;
  }
  if (!hooks_.stop(*pid)) {
    out_ << std::format("maestro doxy: can't stop the host (pid {})\n", *pid);
    return false;
  }
  for (int tries = 0; tries < kDoxyEndTries && running(); ++tries) {
    std::this_thread::sleep_for(kDoxyAnswerEvery);
  }
  fs::remove(pid_file(project_), error);
  out_ << std::format("maestro doxy: the host stopped (pid {})\n", *pid);
  return true;
}

std::expected<pid_t, std::string> DoxyHost::start(const fs::path& html) {
  // Something else on the port (another project's host, an old server):
  // the new host couldn't have it, and its answer would be the other's.
  if (hooks_.answers(kPort)) {
    return std::unexpected(std::format(
        "port {} is taken (another project's host? maestro doxy close "
        "there)",
        kPort));
  }
  const std::expected<pid_t, std::string> pid =
      runner_.start({maestro_.string(), "doxy", "host", html.string()});
  if (!pid) return std::unexpected(pid.error());
  for (int tries = 0; tries < kDoxyAnswerTries; ++tries) {
    if (const std::optional<int> code = runner_.exited(*pid)) {
      return std::unexpected(std::format(
          "the host ended at once (code {}): is port {} taken?", *code, kPort));
    }
    if (hooks_.answers(kPort)) {
      std::error_code error;
      fs::create_directories(pid_file(project_).parent_path(), error);
      std::ofstream(pid_file(project_)) << *pid << '\n';
      return *pid;
    }
    std::this_thread::sleep_for(kDoxyAnswerEvery);
  }
  static_cast<void>(hooks_.stop(*pid));
  return std::unexpected(
      std::format("the host didn't answer on port {} in 5 s", kPort));
}

bool DoxyHost::browse() {
  if (access_.on_pc) {
    out_ << std::format("maestro doxy: open {}\n", url());
    return true;
  }
  // Termux's own am: no adb needed.
  std::vector<std::string> argv = {"timeout", "30"};
  for (std::string& word :
       termux(access_, {"am", "start", "-a", "android.intent.action.VIEW", "-d",
                        url(), std::string(kBrowser)})) {
    argv.push_back(std::move(word));
  }
  const std::expected<Captured, std::string> started = runner_.capture(argv);
  const bool ok = started && started->ok() && !started->out.contains("Error");
  if (!ok) {
    out_ << std::format("maestro doxy: Firefox didn't open; open {}\n", url());
  }
  return ok;
}

int DoxyHost::serve(const fs::path& html, int port) {
  sigset_t ends;
  sigemptyset(&ends);
  sigaddset(&ends, SIGTERM);
  sigaddset(&ends, SIGINT);
  // Blocked before any thread starts, so the server's threads have them
  // blocked too: only the waiter below takes them (a handler can't stop
  // the server: Server::stop() isn't async-signal-safe).
  pthread_sigmask(SIG_BLOCK, &ends, nullptr);
  httplib::Server server;
  if (!server.set_mount_point("/", html.string())) {
    std::println(stderr, "maestro doxy host: no folder {}", html.string());
    return 1;
  }
  std::jthread waiter([&server, ends](const std::stop_token& stop) {
    constexpr timespec kTick{.tv_sec = 0, .tv_nsec = 200'000'000};
    bool ending = false;
    while (!stop.stop_requested()) {
      if (!ending && sigtimedwait(&ends, nullptr, &kTick) > 0) ending = true;
      // Again until listen() returns: a stop before it listens does nothing.
      if (ending) {
        server.stop();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
      }
    }
  });
  const bool served = server.listen("127.0.0.1", port);
  waiter.request_stop();
  return served ? 0 : 1;
}

DoxyDocs::DoxyDocs(Runner& runner, PhoneAccess access, fs::path project,
                   fs::path maestro)
    : host_(runner, access, std::move(project), std::move(maestro), out_) {}

std::string DoxyDocs::open() {
  static_cast<void>(host_.open());  // What went wrong is in what it said.
  return said();
}

std::string DoxyDocs::close() {
  static_cast<void>(host_.close());  // What went wrong is in what it said.
  return said();
}

std::string DoxyDocs::said() {
  std::string text = std::exchange(out_, std::ostringstream{}).str();
  while (text.ends_with('\n')) text.pop_back();
  return text;
}

}  // namespace maestro
