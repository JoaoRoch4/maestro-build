// SPDX-License-Identifier: BSD-3-Clause

#include "testrun.h"

#include <PCH.h>

#include "attributes.h"
#include "options.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

std::string_view trimmed(std::string_view text MAESTRO_LIFETIMEBOUND) {
  constexpr std::string_view kBlanks = " \t\r\n";
  const auto start = text.find_first_not_of(kBlanks);
  if (start == std::string_view::npos) return {};
  const auto end = text.find_last_not_of(kBlanks);
  return text.substr(start, end - start + 1);
}

std::string short_sha(const std::string& sha) { return sha.substr(0, 7); }

// What gh prints for a run, a line each, tab-separated (parse_runs()).
constexpr std::string_view kRunFields = "databaseId,status,conclusion,url";
constexpr std::string_view kRunLine =
    "[.databaseId, .status, .conclusion, .url] | @tsv";

}  // namespace

TestRun::TestRun(Runner& runner, Ui& ui, bool termux, fs::path root)
    : runner_(runner), ui_(ui), termux_(termux), root_(std::move(root)) {}

int TestRun::run(const RunTests& command) {
  if (command.where == TestWhere::kLocal) return local(command.only);
  return cloud();
}

std::vector<CloudRun> TestRun::parse_runs(std::string_view out) {
  std::vector<CloudRun> runs;
  for (auto line_range : std::views::split(out, '\n')) {
    std::string_view line(line_range.begin(), line_range.end());
    if (line.ends_with('\r')) line.remove_suffix(1);
    std::vector<std::string> fields;
    for (auto field : std::views::split(line, '\t')) {
      fields.emplace_back(field.begin(), field.end());
    }
    if (fields.size() != 4 || fields[0].empty()) continue;
    runs.push_back({.id = fields[0],
                    .status = fields[1],
                    .conclusion = fields[2],
                    .url = fields[3]});
  }
  return runs;
}

std::string TestRun::git(const std::vector<std::string>& args) {
  std::vector<std::string> argv = {"git"};
  argv.insert(argv.end(), args.begin(), args.end());
  auto out = runner_.capture(argv);
  if (!out || !out->ok()) return {};
  return std::string(trimmed(out->out));
}

std::expected<std::vector<CloudRun>, std::string> TestRun::runs_of(
    const std::string& commit) {
  auto out = runner_.capture(
      {"gh", "run", "list", "--workflow", std::string(kWorkflow), "--commit",
       commit, "--limit", "10", "--json", std::string(kRunFields), "--jq",
       std::format(".[] | {}", kRunLine)});
  if (!out) return std::unexpected(out.error());
  if (!out->ok()) {
    return std::unexpected(
        std::format("gh run list failed: {}", trimmed(out->out)));
  }
  return parse_runs(out->out);
}

std::expected<int, std::string> TestRun::on_terminal(
    const std::vector<std::string>& argv) {
  ui_.hand_over();
  auto code = runner_.run(argv);
  ui_.take_back();
  return code;
}

int TestRun::cloud() {
  const std::string branch = git({"rev-parse", "--abbrev-ref", "HEAD"});
  if (branch.empty() || branch == "HEAD") {
    return fail(
        "test: no branch here (a detached HEAD?): the cloud tests a "
        "branch; maestro test -l tests here");
  }
  ui_.status(std::format("test: GitHub's {}", branch));
  // The branch as GitHub has it, which the cloud tests.
  (void)runner_.capture({"git", "fetch", "-q", "origin", branch});
  const std::string remote = git({"rev-parse", "origin/" + branch});
  if (remote.empty()) {
    ui_.status("");
    return fail(std::format(
        "test: {} isn't on GitHub: push it (the cloud tests GitHub's), or "
        "maestro test -l",
        branch));
  }
  if (const std::string local = git({"rev-parse", "HEAD"}); local != remote) {
    ui_.say(std::format(
        "test: GitHub's {} is {}, here HEAD is {}: the cloud tests GitHub's; "
        "push to test yours",
        branch, short_sha(remote), short_sha(local)));
  }

  // A run of that commit going or done well; else a new one.
  auto usable = [](const CloudRun& run) {
    return run.conclusion.empty() || run.conclusion == "success";
  };
  auto runs = runs_of(remote);
  if (!runs) {
    ui_.status("");
    return fail(std::format("test: {}", runs.error()));
  }
  auto found = std::ranges::find_if(*runs, usable);
  std::optional<CloudRun> run;
  if (found != runs->end()) run = *found;
  if (!run) {
    ui_.status(std::format("test: a new Tests run of {}", branch));
    auto started = runner_.capture(
        {"gh", "workflow", "run", std::string(kWorkflow), "--ref", branch});
    if (!started || !started->ok()) {
      ui_.status("");
      return fail(std::format(
          "test: gh workflow run failed: {}",
          started ? std::string(trimmed(started->out)) : started.error()));
    }
    // It takes a few seconds to be listed.
    for (int look = 0; look < kDispatchLooks && !run; ++look) {
      runner_.sleep(3);
      auto now = runs_of(remote);
      if (!now) continue;
      auto going = std::ranges::find_if(
          *now, [](const CloudRun& it) { return it.conclusion.empty(); });
      if (going != now->end()) run = *going;
    }
    if (!run) {
      ui_.status("");
      return fail(std::format(
          "test: the new run didn't show up; see gh run list --workflow {}",
          kWorkflow));
    }
  }
  ui_.say(std::format("test: Tests run {} of {} {}: {}", run->id, branch,
                      short_sha(remote), run->url));

  // Followed to its end, the spinner turning meanwhile (the Ui's thread).
  int misses = 0;
  while (run->status != "completed") {
    ui_.status(std::format("test: Tests run {}, {}", run->id, run->status));
    runner_.sleep(kPollSeconds);
    auto out = runner_.capture({"gh", "run", "view", run->id, "--json",
                                std::string(kRunFields), "--jq",
                                std::string(kRunLine)});
    std::vector<CloudRun> seen;
    if (out && out->ok()) seen = parse_runs(out->out);
    if (seen.empty()) {
      // gh or the network failing for a while: the run goes on anyway.
      if (++misses == 5) {
        ui_.status("");
        return fail(std::format(
            "test: can't read run {} (gh run view {}): {}", run->id, run->id,
            out ? std::string(trimmed(out->out)) : out.error()));
      }
      continue;
    }
    misses = 0;
    run = seen.front();
  }
  ui_.status("");
  if (run->conclusion == "success") {
    ui_.say(std::format("test: the Tests passed ({})", run->url));
    return 0;
  }
  ui_.say(std::format(
      "test: the Tests ended in {}: gh run view {} --log-failed",
      run->conclusion.empty() ? "nothing" : run->conclusion, run->id));
  return 1;
}

int TestRun::local(const std::optional<std::string>& only) {
  if (!termux_) {
    return fail(
        "test -l: tests/'s presets are Termux's alone; here, maestro test "
        "(the cloud)");
  }
  const fs::path dir = root_ / kTestsDir;
  std::error_code error;
  if (!fs::is_regular_file(dir / "CMakePresets.json", error)) {
    return fail(std::format("test -l: no {} here",
                            (dir / "CMakePresets.json").string()));
  }
  const std::string preset(kPreset);
  auto in_tests = [&dir](std::vector<std::string> argv) {
    argv.insert(argv.begin(), {"env", "-C", dir.string()});
    return argv;
  };
  std::vector<std::string> ctest = {"ctest", "--preset", preset};
  if (only) ctest.insert(ctest.end(), {"-R", *only});
  const std::vector<std::vector<std::string>> steps = {
      {"cmake", "--preset", preset},
      {"cmake", "--build", "--preset", preset},
      ctest,
  };
  for (const std::vector<std::string>& step : steps) {
    ui_.say(std::format("test: {}", shell_join(step)));
    auto code = on_terminal(in_tests(step));
    if (!code) return fail(std::format("test: {}", code.error()));
    if (*code != 0) return *code;
  }
  return 0;
}

}  // namespace maestro
