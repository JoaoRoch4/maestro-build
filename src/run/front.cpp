// SPDX-License-Identifier: BSD-3-Clause

#include "front.h"

#include <PCH.h>

#include "buildview.h"
#include "host.h"
#include "linecolor.h"
#include "runlog.h"
#include "runs.h"
#include "worker.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// Ctrl+C while the worker is followed: counted, not fatal.
std::atomic<int> g_interrupts = 0;

extern "C" void on_interrupt(int /*signal*/) { ++g_interrupts; }

// SIGINT counted while it lives (no SA_RESTART: a wait wakes up), as it
// was before after.
class CountInterrupts {
 public:
  CountInterrupts() {
    g_interrupts = 0;
    struct sigaction count{};
    count.sa_handler = on_interrupt;
    sigemptyset(&count.sa_mask);
    sigaction(SIGINT, &count, &before_);
  }
  ~CountInterrupts() { sigaction(SIGINT, &before_, nullptr); }
  CountInterrupts(const CountInterrupts&) = delete;
  CountInterrupts& operator=(const CountInterrupts&) = delete;

  static int count() { return g_interrupts.load(); }

 private:
  struct sigaction before_{};
};

// run-termux.sh's and qml-preview.sh's logs, in Termux's $TMPDIR.
fs::path app_log(bool preview) {
  return fs::path(Host::kTermuxPrefix) /
         (preview ? "tmp/qmlpreview.log" : "tmp/qtmediaplayer.log");
}

// A run's worker writes its pid beside its log as it starts: a moment for
// it, then its group stopped (Runs::stop_worker()).
bool stop_run(const fs::path& log) {
  fs::path pid_file = log;
  pid_file.replace_extension(".pid");
  for (int tries = 0; tries < 50; ++tries) {
    std::error_code error;
    if (fs::exists(pid_file, error)) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  std::ifstream file(pid_file);
  pid_t pid = 0;
  if (!(file >> pid)) return false;
  return Runs::stop_worker(pid);
}

}  // namespace

Front::Front(Runner& runner, Options options, std::vector<Target> targets,
             fs::path maestro, PhoneAccess access, std::string_view system,
             Runs::CmdlineOf cmdline_of)
    : runner_(runner),
      options_(std::move(options)),
      targets_(std::move(targets)),
      maestro_(std::move(maestro)),
      access_(access),
      system_(system),
      cmdline_of_(cmdline_of) {}

std::vector<std::string> Front::step_command(
    std::vector<std::string> args) const {
  std::vector<std::string> argv = {maestro_.string(), "step"};
  argv.insert(argv.end(), std::make_move_iterator(args.begin()),
              std::make_move_iterator(args.end()));
  return argv;
}

std::vector<std::string> Front::worker_command(const fs::path& log) const {
  return worker_command(log, options_);
}

std::vector<std::string> Front::worker_command(const fs::path& log,
                                               const Options& options) const {
  // The whole run in native Termux: no `native` round trip per command.
  std::vector<std::string> argv;
  if (access_.through_native) argv.emplace_back("native");
  argv.push_back(maestro_.string());
  argv.insert(argv.end(), {"step", "worker"});
  for (std::string& word : worker_args(options)) {
    argv.push_back(std::move(word));
  }
  argv.insert(argv.end(), {"--native-rerun", "--run-log", log.string()});
  return argv;
}

fs::path Front::log_path(std::time_t now) const {
  if (auto named = options_.value("log-file")) return *named;
  return RunLog::name_for(Runs::kLogs, targets_.front().preset, now);
}

std::expected<void, std::string> Front::prepare(std::ostream& out) {
  auto shown = [&out](std::string_view line) {
    out << line;
    if (!line.ends_with('\n')) out << '\n';
    out.flush();
  };
  auto run_step =
      [&](std::vector<std::string> args) -> std::expected<void, std::string> {
    std::string named;
    for (const std::string& arg : args)
      named += (named.empty() ? "" : " ") + arg;
    auto code = runner_.stream(step_command(std::move(args)), shown);
    if (!code) return std::unexpected(code.error());
    if (*code != 0) {
      return std::unexpected(
          std::format("maestro step {} failed (see above)", named));
    }
    return {};
  };
  // pyright (strict) on the project's Python: src/checks/lintstep.cpp.
  if (const CheckWants wants = CheckWants::of(options_);
      wants.on && wants.python) {
    if (auto done = run_step({"pyright"}); !done) return done;
  }
  // The cloud (-g) is the worker's first step (Worker::steps()), so the
  // build's window opens at once and shows it.
  if (!(options_.has("termux") || options_.has("no-install") ||
        options_.has("check-only"))) {
    // adb connected here, where its port prompt has a terminal
    // (src/phone/phone.cpp); the worker finds the connection.
    std::vector<std::string> args = {"install", targets_.front().preset,
                                     "--connect-only"};
    if (auto port = options_.value("port")) {
      args.insert(args.end(), {"--port", *port});
    }
    out.flush();
    auto code = runner_.run(step_command(std::move(args)));
    connected_ = code && *code == 0;
  }
  return {};
}

int Front::launch(std::ostream& terminal) {
  const std::expected<Started, int> started = start(terminal);
  if (!started) return started.error();
  if (options_.has("background")) {
    terminal << std::format(
        "running in the background: maestro tail follows it; {}\n", kStopHint);
    return 0;
  }
  return after(follow(started->worker, started->log, started->offset, terminal),
               *started, terminal);
}

std::expected<Front::Started, int> Front::start(std::ostream& terminal) {
  // One build at a time on the same folders (the user, 2026-12-20: "Testa o
  // bug dele mandar a build atual pra bkg e começar uma nova"). The menu
  // already waited for a run left in the background (the Shell's
  // another-run), but `maestro B`, `again` and the MCP started a second
  // worker beside it, both on the same build folders. Every run starts
  // here, so the wait is here.
  if (const std::optional<fs::path> other =
          Runs(Runs::kLogs).running(cmdline_of_)) {
    terminal << std::format(
        "maestro: a build still goes ({}): maestro alone opens its window "
        "again, maestro tail follows it, {}; then build again\n",
        other->string(), kStopHint);
    return std::unexpected(2);
  }
  const std::time_t now = std::time(nullptr);
  const fs::path log = log_path(now);
  std::error_code error;
  if (log.has_parent_path()) fs::create_directories(log.parent_path(), error);
  {
    std::ofstream file(log, std::ios::trunc);
    if (!file) {
      terminal << std::format("maestro: can't write {}\n", log.string());
      return std::unexpected(1);
    }
    RunLog::prune(Runs::kLogs);
    StampedBuf stamped({&terminal, &file}, RunLog::start_of(log).value_or(now));
    std::ostream out(&stamped);
    out << std::format("log: {} (on {})\n", log.string(), system_);
    out.flush();
    if (auto prepared = prepare(out); !prepared) {
      out << std::format("\nmaestro: {}\n", prepared.error());
      return std::unexpected(1);
    }
  }
  const std::uintmax_t offset = fs::file_size(log, error);
  auto worker = runner_.start(worker_command(log));
  if (!worker) {
    terminal << std::format("maestro: {}\n", worker.error());
    return std::unexpected(1);
  }
  return Started{.worker = *worker, .log = log, .offset = offset};
}

std::expected<Front::Started, std::string> Front::restart(
    const Started& paused) {
  const std::time_t now = std::time(nullptr);
  {
    std::ofstream file(paused.log, std::ios::app);
    if (!file) return std::unexpected("can't write " + paused.log.string());
    StampedBuf stamped({&file}, RunLog::start_of(paused.log).value_or(now));
    std::ostream out(&stamped);
    out << "maestro: resumed: the same build, on what it built so far\n";
    out.flush();
  }
  // What would undo the pause's point, or ask the phone again: --clean
  // would delete what it built, --free-memory close the user's apps again.
  static constexpr auto kNotAgain =
      std::to_array<std::string_view>({"clean", "free-memory"});
  Options resumed = options_;
  for (const std::string_view name : kNotAgain) resumed.set(name, false);
  std::error_code error;
  const std::uintmax_t offset = fs::file_size(paused.log, error);
  auto worker = runner_.start(worker_command(paused.log, resumed));
  if (!worker) return std::unexpected(worker.error());
  return Started{.worker = *worker, .log = paused.log, .offset = offset};
}

int Front::after(std::optional<int> code, const Started& started,
                 std::ostream& terminal) {
  if (!code) return 130;
  std::error_code error;
  if (*code != 0 && fs::file_size(started.log, error) <= started.offset) {
    std::string command;
    for (const std::string& arg : worker_command(started.log)) {
      command += (command.empty() ? "" : " ") + arg;
    }
    terminal << std::format(
        "\nmaestro: the worker ended with code {} before writing a line (run "
        "it by hand to see why: {})\n",
        *code, command);
  }
  if (*code == 0 && options_.has("log") && !options_.has("no-run")) {
    return follow_app(terminal);
  }
  return *code;
}

bool Front::stop(const fs::path& log) { return stop_run(log); }

std::optional<int> Front::follow(pid_t worker, const fs::path& log,
                                 std::uintmax_t offset,
                                 std::ostream& terminal) {
  CountInterrupts interrupts;
  LogTail tail(log, offset);
  const bool colored = LineColor::wanted();
  // On a terminal, the build's view (src/ui/buildview.h): each line a
  // numbered message with its hours and how long it took, the last one with
  // npm's spinner, and on the floor the phase, the progress and the
  // stopwatch; drawn again when the terminal's width changes. Off one, the
  // lines as they are.
  BuildView view;
  const std::time_t start = RunLog::start_of(log).value_or(std::time(nullptr));
  const auto elapsed = [start] {
    return std::max<std::int64_t>(
        0, static_cast<std::int64_t>(std::time(nullptr) - start));
  };
  auto show = [&](const std::string& line) {
    if (colored) {
      view.line(terminal, line);
    } else {
      terminal << line;
    }
  };
  bool stopping = false;
  while (true) {
    for (const std::string& line : tail.lines()) show(line);
    if (colored) view.tick(terminal, elapsed());
    terminal.flush();
    if (const std::optional<int> code = runner_.exited(worker)) {
      // Its last lines, written before it ended.
      for (const std::string& line : tail.rest()) show(line);
      // The floor gives way to the run's summary, in one line.
      if (colored) view.finish(terminal, elapsed());
      terminal.flush();
      return code;
    }
    if (CountInterrupts::count() >= 2) {
      // The last message stays, `…` for its spinner: the run goes on.
      if (colored) view.leave(terminal);
      terminal << std::format(
          "\nmaestro: the run goes on in the background: maestro tail "
          "follows it again; {}\n",
          kStopHint);
      terminal.flush();
      return std::nullopt;
    }
    if (CountInterrupts::count() == 1 && !stopping) {
      // Ctrl+C stops the run (2026-10-25, the user: "não consegui
      // cancelar"), and this follows it to its end: the boost undone.
      stopping = true;
      if (colored) view.clear(terminal);
      terminal << "\nmaestro: stopping the run (Ctrl+C again leaves it "
                  "running)\n";
      terminal.flush();
      stop_run(log);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
}

int Front::follow_app(std::ostream& terminal) {
  if (options_.has("termux")) {
    const fs::path log = app_log(options_.has("preview"));
    terminal << std::format("\n==> {}; Ctrl+C to stop\n", log.string());
    terminal.flush();
    (void)runner_.run({"tail", "-n", "+1", "-F", log.string()});
    terminal << '\n';
    return 0;
  }
  if (!connected_) {
    terminal << "maestro: --log needs adb\n";
    return 0;
  }
  auto code = runner_.run(
      step_command({"install", targets_.front().preset, "--log-only"}));
  // Ctrl+C ends the log, as it always did.
  if (code && *code == 130) terminal << '\n';
  return 0;
}

}  // namespace maestro
