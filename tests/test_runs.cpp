// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "runs.h"

using maestro::Runs;

namespace fs = std::filesystem;
using namespace std::string_view_literals;

namespace {

// A folder of its own under the system's temporary one, gone at the end.
class Folder {
 public:
  Folder()
      : path_(fs::temp_directory_path() /
              ("maestro-runs-" + std::to_string(getpid()))) {
    fs::remove_all(path_);
    fs::create_directories(path_);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code error;
    fs::remove_all(path_, error);
  }

  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

void write(const fs::path& path, const std::string& text,
           fs::file_time_type changed) {
  std::ofstream(path) << text;
  fs::last_write_time(path, changed);
}

std::string cmdline_of(pid_t pid) {
  std::ifstream in("/proc/" + std::to_string(pid) + "/cmdline",
                   std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// `sh -c 'sleep 30; :' <mark>` leading a process group of its own, as a
// worker leads its session; its cmdline is checked once it has exec'd.
pid_t sleeper(const std::string& mark) {
  posix_spawnattr_t attributes;
  posix_spawnattr_init(&attributes);
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
  posix_spawnattr_setpgroup(&attributes, 0);
  std::vector<std::string> args = {"sh", "-c", "sleep 30; :", mark};
  std::vector<char*> argv;
  argv.reserve(args.size() + 1);
  for (std::string& arg : args) argv.push_back(arg.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int error =
      posix_spawnp(&pid, "sh", nullptr, &attributes, argv.data(), environ);
  posix_spawnattr_destroy(&attributes);
  REQUIRE(error == 0);
  // Until the exec, /proc shows this test's own arguments.
  for (int i = 0; i < 200 && cmdline_of(pid).find(mark) == std::string::npos;
       ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return pid;
}

}  // namespace

TEST_CASE("the runs' files: the newest first, only the runs'", "[runs]") {
  Folder logs;
  const auto now = fs::file_time_type::clock::now();
  write(logs.path() / "buildApk-android-1.log", "",
        now - std::chrono::hours(2));
  write(logs.path() / "buildApk-android-2.log", "",
        now - std::chrono::hours(1));
  write(logs.path() / "buildApk-android-1.pid", "1\n", now);
  write(logs.path() / "gradle-android-3.log", "", now);
  const Runs runs(logs.path());
  CHECK(runs.files(".log") ==
        std::vector<fs::path>{logs.path() / "buildApk-android-2.log",
                              logs.path() / "buildApk-android-1.log"});
  CHECK(runs.files(".pid") ==
        std::vector<fs::path>{logs.path() / "buildApk-android-1.pid"});
  CHECK(runs.newest_log() ==
        std::optional<fs::path>(logs.path() / "buildApk-android-2.log"));
  CHECK(Runs(logs.path() / "none").files(".log").empty());
  CHECK_FALSE(Runs(logs.path() / "none").newest_log().has_value());
}

TEST_CASE("a worker: --native-rerun is one of its arguments", "[runs]") {
  CHECK(
      Runs::is_worker("python\0main.py\0-x\0--native-rerun\0--run-log\0a\0"sv));
  CHECK(Runs::is_worker("python\0--native-rerun"sv));
  CHECK_FALSE(Runs::is_worker("python\0main.py\0--native-rerunx\0"sv));
  CHECK_FALSE(Runs::is_worker("tail\0-F\0logs/buildApk-a.log\0"sv));
  CHECK_FALSE(Runs::is_worker(""sv));
}

TEST_CASE("stop: the newest worker's group, never another process", "[runs]") {
  Folder logs;
  const auto now = fs::file_time_type::clock::now();
  const pid_t worker = sleeper("--native-rerun");
  const pid_t other = sleeper("not-a-worker");
  // The newest pid file names a process that is no worker (a pid reused
  // since its run died): passed over for the older one's worker.
  write(logs.path() / "buildApk-a.pid", std::to_string(worker) + "\n",
        now - std::chrono::minutes(1));
  write(logs.path() / "buildApk-b.pid", std::to_string(other), now);
  const Runs runs(logs.path());
  CHECK(runs.stop_newest() ==
        std::optional<fs::path>(logs.path() / "buildApk-a.log"));
  int status = 0;
  REQUIRE(waitpid(worker, &status, 0) == worker);
  CHECK(WIFSIGNALED(status));
  CHECK(WTERMSIG(status) == SIGTERM);
  // The other goes on; and with no worker left, nothing is stopped.
  CHECK(waitpid(other, &status, WNOHANG) == 0);
  fs::remove(logs.path() / "buildApk-a.pid");
  CHECK_FALSE(runs.stop_newest().has_value());
  CHECK(waitpid(other, &status, WNOHANG) == 0);
  killpg(other, SIGKILL);
  waitpid(other, &status, 0);
}

namespace {

// What /proc says of a pid: 41 and 42 are workers, 43 a shell; others gone.
std::string fake_cmdline(pid_t pid) {
  if (pid == 41 || pid == 42) {
    return std::string("maestro\0step\0worker\0--native-rerun\0", 35);
  }
  if (pid == 43) return std::string("bash\0", 5);
  return {};
}

}  // namespace

TEST_CASE("running: the newest run whose worker still goes", "[runs]") {
  // The menu asks this before a build (the user, 2026-12-18: "corrige ele
  // ... iniciar duas builds"): a run left in the background is still one.
  Folder folder;
  const auto now = fs::file_time_type::clock::now();
  const fs::path logs = folder.path();
  write(logs / "buildApk-android-1.log", "", now - std::chrono::hours(2));
  write(logs / "buildApk-android-1.pid", "41\n", now - std::chrono::hours(2));
  write(logs / "buildApk-android-2.log", "", now - std::chrono::hours(1));
  write(logs / "buildApk-android-2.pid", "999\n", now - std::chrono::hours(1));
  const Runs runs(logs);
  // The newest pid is gone (a run killed with its .pid left): the older one
  // still goes.
  REQUIRE(runs.running(&fake_cmdline) ==
          std::optional(logs / "buildApk-android-1.log"));
  // Its pid taken by another program: no run.
  write(logs / "buildApk-android-1.pid", "43\n", now - std::chrono::hours(2));
  CHECK_FALSE(runs.running(&fake_cmdline).has_value());
}

TEST_CASE("running: no folder, no pid, a pid that isn't one: no run",
          "[runs]") {
  Folder folder;
  CHECK_FALSE(Runs(folder.path() / "none").running(&fake_cmdline));
  const auto now = fs::file_time_type::clock::now();
  write(folder.path() / "buildApk-x.pid", "not a pid", now);
  CHECK_FALSE(Runs(folder.path()).running(&fake_cmdline));
  // This test itself is not a worker.
  write(folder.path() / "buildApk-x.pid", std::to_string(getpid()), now);
  CHECK_FALSE(Runs(folder.path()).running());
}
