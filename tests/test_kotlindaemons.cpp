// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "kotlindaemons.h"

namespace fs = std::filesystem;
using maestro::KotlinDaemons;

namespace {

// A /proc of the tests': a folder per pid with its cmdline, removed with it.
class FakeProc {
 public:
  FakeProc()
      : root_(fs::temp_directory_path() /
              std::format("maestro-test-proc-{}", ::getpid())) {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  ~FakeProc() {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  FakeProc(const FakeProc&) = delete;
  FakeProc& operator=(const FakeProc&) = delete;

  const fs::path& root() const { return root_; }

  // A process with argv, each argument ended by a NUL as Linux has them.
  void add(pid_t pid, const std::vector<std::string>& argv) const {
    const fs::path folder = root_ / std::to_string(pid);
    fs::create_directories(folder);
    std::ofstream file(folder / "cmdline", std::ios::binary);
    for (const std::string& arg : argv) file << arg << '\0';
  }

 private:
  fs::path root_;
};

// The signals a stop sent, never to a real process.
struct Signals {
  std::vector<std::pair<pid_t, int>> sent;
  std::set<pid_t> refused;

  KotlinDaemons::Kill kill() {
    return [this](pid_t pid, int signal) {
      sent.emplace_back(pid, signal);
      return refused.contains(pid) ? -1 : 0;
    };
  }
};

const std::string kJava = "/usr/lib/jvm/bin/java";

}  // namespace

TEST_CASE("the compile daemons: their main class a whole argument",
          "[kotlin]") {
  const FakeProc proc;
  proc.add(40, {kJava, "-Xmx2g", std::string(KotlinDaemons::kDaemon)});
  proc.add(12, {kJava, std::string(KotlinDaemons::kDaemon), "--x"});
  // Gradle's own daemon, and the class's name inside another argument.
  proc.add(20, {kJava, "org.gradle.launcher.daemon.bootstrap.GradleDaemon"});
  proc.add(30, {"bash", "-c", "echo KotlinCompileDaemon"});
  // Not a process: /proc's other entries, and a pid with no cmdline.
  fs::create_directories(proc.root() / "self");
  fs::create_directories(proc.root() / "77");
  // maestro itself never.
  proc.add(::getpid(), {kJava, std::string(KotlinDaemons::kDaemon)});
  const KotlinDaemons kotlin(proc.root());
  CHECK(kotlin.daemons() == std::vector<pid_t>{12, 40});
  CHECK_FALSE(kotlin.building());
}

TEST_CASE("idle, each daemon gets SIGTERM", "[kotlin]") {
  const FakeProc proc;
  proc.add(7, {kJava, std::string(KotlinDaemons::kDaemon)});
  proc.add(9, {kJava, std::string(KotlinDaemons::kDaemon)});
  Signals signals;
  signals.refused = {9};
  CHECK(KotlinDaemons(proc.root()).stop_idle(signals.kill()) == 1);
  CHECK(signals.sent ==
        std::vector<std::pair<pid_t, int>>{{7, SIGTERM}, {9, SIGTERM}});
}

TEST_CASE("while a Gradle build runs, none is stopped", "[kotlin]") {
  for (const std::string_view client : KotlinDaemons::kGradleClients) {
    const FakeProc proc;
    proc.add(7, {kJava, std::string(KotlinDaemons::kDaemon)});
    proc.add(50, {kJava, "-classpath", "gradle-wrapper.jar",
                  std::string(client), "assembleRelease"});
    Signals signals;
    const KotlinDaemons kotlin(proc.root());
    CHECK(kotlin.building());
    CHECK(kotlin.stop_idle(signals.kill()) == 0);
    CHECK(signals.sent.empty());
  }
}

TEST_CASE("no proc: no daemons, no build", "[kotlin]") {
  const KotlinDaemons kotlin("/nonexistent/maestro-proc");
  Signals signals;
  CHECK(kotlin.daemons().empty());
  CHECK_FALSE(kotlin.building());
  CHECK(kotlin.stop_idle(signals.kill()) == 0);
}
