// SPDX-License-Identifier: BSD-3-Clause

#include "worker.h"

#include <PCH.h>

#include "host.h"
#include "kotlindaemons.h"
#include "linecolor.h"
#include "onlineclock.h"
#include "project.h"
#include "runlog.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A SIGTERM to the worker's group: the steps stop at the next one, and the
// boost is undone on the way out.
std::atomic<bool> g_terminated = false;

extern "C" void on_terminate(int /*signal*/) { g_terminated = true; }

// The readable outputs, in order (their files: cppchecks.h).
constexpr std::array<std::string_view, 3> kOutputs = {"ast", "ir", "asm"};

// Gradle at info always: its whole output goes to the APK step's own log
// (ApkOutput), the screen shows its gist. androiddeployqt runs gradlew with
// nothing but assembleRelease, so the settings go in as -D properties.
constexpr std::string_view kInfoGradle = "-Dorg.gradle.logging.level=info";
// --verbose: each Maven download logged, every deprecation, whole traces.
constexpr std::string_view kVerboseGradle =
    "-Dorg.gradle.logging.level=info -Dorg.gradle.warning.mode=all "
    "-Dorg.gradle.logging.stacktrace=all";

// The worker off `native`'s terminal (worker.py's detach_from_terminal()):
// stdin on /dev/null, stdout and stderr into log, and a session of its own.
// In a group of its own on that terminal it was a background job of it, and
// the first child that touched it was stopped by SIGTTIN for good. Started
// by the front (a session already), setsid() fails, and that's fine.
void detach(const fs::path& log) {
  const int null = open("/dev/null", O_RDONLY);
  if (null >= 0) {
    dup2(null, STDIN_FILENO);
    if (null != STDIN_FILENO) close(null);
  }
  const int file = open(log.c_str(), O_WRONLY | O_APPEND | O_CREAT, 0644);
  if (file >= 0) {
    dup2(file, STDOUT_FILENO);
    dup2(file, STDERR_FILENO);
    if (file > STDERR_FILENO) close(file);
  }
  if (getsid(0) != getpid()) setsid();
}

}  // namespace

CheckWants CheckWants::of(const Options& options) {
  CheckWants wants;
  wants.on = (options.has("check") || options.has("check-only")) &&
             !options.has("no-check");
  for (std::string_view kind : kOutputs) {
    if (options.has(kind)) wants.outputs.emplace_back(kind);
  }
  const std::vector<std::string> only = options.values("only");
  auto named = [&](std::string_view extension) {
    return !(options.has("check-only") && !only.empty() &&
             std::ranges::none_of(only, [&](const std::string& text) {
               return text.contains(extension);
             }));
  };
  wants.qml = named(".qml");
  wants.python = named(".py");
  return wants;
}

Worker::Worker(Runner& runner, Options options, std::vector<Target> targets,
               fs::path maestro, bool on_pc, std::ostream& out,
               std::function<bool()> interrupted)
    : runner_(runner),
      options_(std::move(options)),
      targets_(std::move(targets)),
      maestro_(std::move(maestro)),
      on_pc_(on_pc),
      out_(out),
      interrupted_(std::move(interrupted)) {}

std::expected<void, WorkerStop> Worker::step(std::vector<std::string> args) {
  if (interrupted_()) return std::unexpected(WorkerStop{true, {}});
  std::vector<std::string> argv = {maestro_.string(), "step"};
  argv.insert(argv.end(), args.begin(), args.end());
  auto code = runner_.stream(argv, [this](std::string_view line) {
    out_ << line;
    if (!line.ends_with('\n')) out_ << '\n';
    out_.flush();
  });
  // Stopped while it ran: the SIGTERM reached the step too.
  if (interrupted_()) return std::unexpected(WorkerStop{true, {}});
  if (!code) return std::unexpected(WorkerStop{false, code.error()});
  if (*code != 0) {
    std::string named;
    for (const std::string& arg : args)
      named += (named.empty() ? "" : " ") + arg;
    return std::unexpected(WorkerStop{
        false, std::format("maestro step {} failed (see above)", named)});
  }
  return {};
}

std::expected<void, WorkerStop> Worker::steps() {
  if (options_.has("cloud")) {
    // gh on either side: found or started, watched, logged, downloaded
    // (src/steps/cloudstep.cpp). Here, not in the front, so the build's
    // window follows it from its first line (the user, 2026-12-18: "quando
    // o programa abre no terminal e não mostra a interface, quando é o caso
    // de quando você inicia a compilação na nuvem").
    std::vector<std::string> cloud = {"cloud"};
    for (const Target& target : targets_) {
      cloud.push_back(std::format("{}:{}", target.preset, target.cloud));
    }
    if (auto done = step(std::move(cloud)); !done) return done;
    for (const Target& each : targets_) {
      const fs::path wanted = each.is_termux()
                                  ? fs::path(each.build_dir) / "MediaPlayerApp"
                                  : fs::path(each.unsigned_apk());
      std::error_code error;
      if (!fs::exists(wanted, error)) {
        return std::unexpected(WorkerStop{
            false, std::format("no cloud build ({}) after maestro step cloud",
                               wanted.string())});
      }
    }
    return options_.has("termux") ? open_termux() : install_all();
  }
  // The battery and the boost are the phone's, when it builds.
  const bool phone_builds = !on_pc_;
  if (phone_builds) {
    std::vector<std::string> battery = {"battery"};
    if (options_.has("force")) battery.emplace_back("--force");
    if (auto done = step(std::move(battery)); !done) return done;
  }
  if (phone_builds && options_.has("free-memory")) {
    std::vector<std::string> free = {"free-memory"};
    if (options_.has("browsers-on")) free.emplace_back("--browsers-on");
    if (auto done = step(std::move(free)); !done) return done;
  }
  // The boost around the builds, the checks and with --all the installs,
  // undone at the very end even when a step failed (the user, 2026-11-25:
  // -A doesn't repeat it). One APK opens once installed: after the unboost,
  // or a frozen app wouldn't open.
  const bool boost = phone_builds && !options_.has("no-boost");
  if (boost) {
    std::vector<std::string> on = {"boost"};
    if (options_.has("browsers-on")) on.emplace_back("--browsers-on");
    if (auto done = step(std::move(on)); !done) return done;
  }
  std::expected<void, WorkerStop> done = boosted();
  if (boost) {
    // Even after a stop: undoing it is what the stop asks.
    auto interrupted = std::move(interrupted_);
    interrupted_ = [] { return false; };
    auto undone = step({"unboost"});
    interrupted_ = std::move(interrupted);
    if (done && !undone) return undone;
  }
  if (!done || options_.has("check-only")) return done;
  if (options_.has("termux")) return open_termux();
  if (options_.has("all")) return {};
  return install_all();
}

std::expected<void, WorkerStop> Worker::boosted() {
  if (options_.has("check-only")) return lint(targets_.front());
  // Once for every target, before the first: the build packs the .opus files
  // (the user, 2026-12-23: "faz o maestro B chamar o maestro sounds e
  // empacotar no app").
  if (auto done = step({"sounds"}); !done) return done;
  for (const Target& each : targets_) {
    if (auto done = build(each); !done) return done;
  }
  for (const Target& each : targets_) {
    if (auto done = lint(each); !done) return done;
  }
  if (options_.has("all") && !options_.has("termux")) return install_all();
  return {};
}

std::expected<void, WorkerStop> Worker::build(const Target& target) {
  std::vector<std::string> args = {"target", target.preset};
  if (options_.has("clean")) args.emplace_back("--clean");
  if (auto jobs = options_.value("jobs")) {
    args.insert(args.end(), {"--jobs", *jobs});
  }
  if (options_.has("verbose")) args.emplace_back("--verbose");
  return step(std::move(args));
}

std::expected<void, WorkerStop> Worker::lint(const Target& target) {
  const CheckWants wants = CheckWants::of(options_);
  // The memory Gradle's idle daemon held, for the checks.
  if (target.uses_gradle() && wants.on && !gradle_stopped_) {
    gradle_stopped_ = true;
    if (auto done = step({"gradle-stop", target.preset}); !done) return done;
  }
  if (!wants.on && wants.outputs.empty() && !options_.has("doc")) return {};
  std::vector<std::string> args = {"lint", target.preset};
  if (wants.on) args.emplace_back("--check");
  if (wants.qml) args.emplace_back("--qml");
  for (const std::string& kind : wants.outputs) args.push_back("--" + kind);
  if (options_.has("doc")) args.emplace_back("--doc");
  for (const std::string& text : options_.values("only")) {
    args.insert(args.end(), {"--only", text});
  }
  if (options_.has("check-only")) args.emplace_back("--only-checks");
  if (auto jobs = options_.value("jobs")) {
    args.insert(args.end(), {"--jobs", *jobs});
  }
  return step(std::move(args));
}

std::expected<void, WorkerStop> Worker::install_all() {
  // Signed, then installed; opened only when the run makes one: --all and a
  // queue (-xXD; the user, 2026-12-06: "em build em fila nao abre") open
  // none.
  for (const Target& target : targets_) {
    if (auto done = step({"sign", target.preset}); !done) return done;
    if (options_.has("no-install")) continue;
    // adb or rish: src/phone/phone.cpp. No prompt here (no terminal), and the
    // app's log is the front's, once the worker is over.
    std::vector<std::string> args = {"install", target.preset};
    if (auto port = options_.value("port")) {
      args.insert(args.end(), {"--port", *port});
    }
    args.emplace_back("--no-prompt");
    if (targets_.size() == 1 && !options_.has("no-run")) {
      args.emplace_back("--open");
    }
    if (auto done = step(std::move(args)); !done) return done;
  }
  return {};
}

std::expected<void, WorkerStop> Worker::open_termux() {
  // --all and a queue (-txD) make several and open none.
  if (options_.has("no-run") || targets_.size() > 1) return {};
  std::vector<std::string> args = {"x11", targets_.front().preset};
  if (options_.has("preview")) args.emplace_back("--preview");
  return step(std::move(args));
}

void Worker::stop_daemons() {
  if (options_.has("cloud")) return;
  const auto gradle = std::ranges::find_if(
      targets_, [](const Target& target) { return target.uses_gradle(); });
  if (gradle == targets_.end()) return;
  // Once: gradlew --stop stops every daemon of that Gradle. Never a stop.
  auto interrupted = std::move(interrupted_);
  interrupted_ = [] { return false; };
  (void)step({"gradle-stop", gradle->preset});
  interrupted_ = std::move(interrupted);
  const int stopped = KotlinDaemons().stop_idle(
      [](pid_t pid, int signal) { return ::kill(pid, signal); });
  if (stopped > 0) {
    out_ << std::format("kotlin: {} compile daemon(s) stopped\n", stopped);
  }
}

std::vector<std::pair<std::string, std::string>> Worker::environment(
    std::string_view gradle_opts, std::string_view path, bool verbose,
    bool on_pc, bool jdk) {
  std::string options(gradle_opts);
  if (!options.empty()) options += ' ';
  options += verbose ? kVerboseGradle : kInfoGradle;
  std::vector<std::pair<std::string, std::string>> set = {
      {"GRADLE_OPTS", options}};
  if (on_pc) return set;
  // A job started by `native` has the container's PATH, which natively
  // misses Termux's own folders.
  const std::string home(Host::kTermuxHome);
  std::string termux_path =
      std::format("{}/.local/bin:{}/rish:{}/bin:/system/bin", home, home,
                  Host::kTermuxPrefix);
  if (!path.empty()) termux_path += std::format(":{}", path);
  if (jdk) {
    set.emplace_back("JAVA_HOME", Worker::jdk().string());
    termux_path = std::format("{}/bin:{}", Worker::jdk().string(), termux_path);
  }
  set.emplace_back("PATH", termux_path);
  set.emplace_back("RISH_APPLICATION_ID", "com.termux");
  return set;
}

fs::path Worker::jdk() {
  return fs::path(Host::kTermuxPrefix) / "lib/jvm/java-25-openjdk";
}

int run_worker(Runner& runner, const Options& options,
               std::vector<Target> targets, const fs::path& log, bool on_pc) {
  const std::time_t now = std::time(nullptr);
  const std::time_t began = RunLog::start_of(log).value_or(now);
  const auto start = std::chrono::steady_clock::now();
  detach(log);
  struct sigaction stop{};
  stop.sa_handler = on_terminate;
  sigemptyset(&stop.sa_mask);
  sigaction(SIGTERM, &stop, nullptr);
  std::ostream raw(std::cout.rdbuf());
  StampedBuf stamped({&raw}, began);
  std::ostream out(&stamped);
  const char* gradle_opts = std::getenv("GRADLE_OPTS");
  const char* path = std::getenv("PATH");
  std::error_code error;
  const bool jdk = fs::exists(Worker::jdk() / "bin/java", error);
  for (const auto& [name, value] : Worker::environment(
           gradle_opts == nullptr ? "" : gradle_opts,
           path == nullptr ? "" : path, options.has("verbose"), on_pc, jdk)) {
    setenv(name.c_str(), value.c_str(), 1);
  }
  // The hour from the internet (src/core/onlineclock.h), asked beside the
  // run's first steps (a second or two): from its answer on, the stamps'
  // hours are corrected (RunLog::clock_offset()). What it found goes to the
  // last line, once the thread is done. After the setenv()s: getenv() (its
  // and OpenSSL's) beside a setenv() is a data race.
  std::promise<std::optional<OnlineClock::Reading>> clock_found;
  std::future<std::optional<OnlineClock::Reading>> clock_reading =
      clock_found.get_future();
  std::jthread clock_check([&clock_found] {
    std::optional<OnlineClock::Reading> reading = OnlineClock().measure();
    if (reading) RunLog::set_clock_offset(reading->offset);
    clock_found.set_value(std::move(reading));
  });
  if (!on_pc && !jdk) {
    out << std::format(
        "maestro: no {} (pkg install openjdk-25): Gradle runs on Termux's "
        "default java\n",
        Worker::jdk().string());
  }
  fs::path pid_file = log;
  pid_file.replace_extension(".pid");
  std::ofstream(pid_file) << getpid() << '\n';
  Worker worker(runner, options, std::move(targets), self_path(), on_pc, out,
                [] { return g_terminated.load(); });
  const std::expected<void, WorkerStop> done = worker.steps();
  worker.stop_daemons();
  fs::remove(pid_file, error);
  if (!done) {
    out << (done.error().interrupted
                ? std::string("\nmaestro: interrupted\n")
                : std::format("\nmaestro: {}\n", done.error().message));
    out.flush();
    return done.error().interrupted ? 130 : 1;
  }
  const std::time_t ended = std::time(nullptr);
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - start;
  // The end's date only when the run crossed midnight.
  const std::string end = RunLog::day(ended) == RunLog::day(began)
                              ? RunLog::hour(ended)
                              : RunLog::clock(ended);
  out << std::format(
      "\nDone in {} ({} → {}; this worker {:.0f} s; clock {}).\n",
      LineColor::length(ended - began), RunLog::clock(began), end, took.count(),
      OnlineClock::describe(clock_reading.get()));
  out.flush();
  return 0;
}

}  // namespace maestro
