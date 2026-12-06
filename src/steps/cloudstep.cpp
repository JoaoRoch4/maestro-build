// SPDX-License-Identifier: BSD-3-Clause

#include "cloudstep.h"

#include <PCH.h>

#include "runs.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

std::string trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

std::vector<std::string> lines_of(std::string_view text) {
  std::vector<std::string> lines;
  for (auto line : std::views::split(text, '\n')) {
    lines.emplace_back(std::string_view(line));
  }
  if (!lines.empty() && lines.back().empty()) lines.pop_back();
  return lines;
}

std::string clock_now() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_r(&now, &local);
  std::array<char, 16> text{};
  std::strftime(text.data(), text.size(), "%H:%M:%S", &local);
  return text.data();
}

// Captured, or a failure that says why it didn't start.
Captured quiet(Runner& runner, int seconds, std::vector<std::string> argv) {
  argv.insert(argv.begin(), {"timeout", std::to_string(seconds)});
  auto captured = runner.capture(argv);
  return captured ? *captured : Captured{127, captured.error()};
}

}  // namespace

CloudStep::CloudStep(Runner& runner, fs::path root, std::ostream& out)
    : runner_(runner), root_(std::move(root)), out_(out) {}

std::string CloudStep::workflow(const Target& target) {
  return target.is_termux() ? "build-termux.yml" : "build-apk.yml";
}

std::string CloudStep::artifact(const Target& target) {
  if (target.is_termux()) return "MediaPlayerApp-termux-" + target.cloud;
  return target.cloud == "release" ? "MediaPlayerApp-unsigned"
                                   : "MediaPlayerApp-" + target.cloud;
}

std::string CloudStep::artifact_file(const Target& target) {
  if (target.is_termux()) {
    return std::format("{}/MediaPlayerApp-{}.tar.gz", target.build_dir,
                       target.preset);
  }
  return target.unsigned_apk();
}

std::optional<std::string> CloudStep::run_title(const Target& target) {
  if (target.is_termux()) return std::format("Build Termux ({})", target.cloud);
  if (target.cloud == "release") return std::nullopt;
  return std::format("Build APK ({})", target.cloud);
}

std::string CloudStep::label(const Target& target) {
  std::vector<std::string> parts;
  if (target.is_termux()) parts.emplace_back("termux");
  if (target.cloud != "release") parts.push_back(target.cloud);
  if (parts.empty()) return "cloud";
  std::string joined;
  for (const std::string& part : parts) {
    joined += (joined.empty() ? "" : ", ") + part;
  }
  return std::format("cloud ({})", joined);
}

std::vector<CloudBuildRun> CloudStep::runs_of(
    const Target& target, const std::vector<CloudBuildRun>& runs) {
  const std::optional<std::string> title = run_title(target);
  std::vector<CloudBuildRun> found;
  for (const CloudBuildRun& run : runs) {
    // The app's: every run that isn't a debuggable variant's.
    const bool debuggable_title = run.displayTitle == "Build APK (debug)" ||
                                  run.displayTitle == "Build APK (relDbg)";
    if (title ? run.displayTitle == *title : !debuggable_title) {
      found.push_back(run);
    }
  }
  return found;
}

std::vector<std::string> CloudStep::dispatch_inputs(const Target& target) {
  if (target.cloud == "release" && !target.is_termux()) return {};
  return {"-f", "variant=" + target.cloud};
}

bool CloudStep::failed(std::string_view why) {
  out_ << std::format("\nmaestro: {}\n", why) << std::flush;
  return false;
}

std::string CloudStep::git_out(std::vector<std::string> args) {
  args.insert(args.begin(), "git");
  const Captured done = quiet(runner_, 120, args);
  return done.ok() ? trimmed(done.out) : std::string();
}

bool CloudStep::build(const std::vector<Target>& targets) {
  if (!runner_.capture({"sh", "-c", "command -v gh"})
           .value_or(Captured{1, ""})
           .ok()) {
    return failed("--cloud needs gh (GitHub's CLI), logged in");
  }
  const std::optional<std::string> remote = commit();
  if (!remote) return false;
  std::vector<std::pair<Target, std::string>> found;
  for (const Target& target : targets) {
    const std::optional<std::string> id = run(target, *remote);
    if (!id) return false;
    found.emplace_back(target, *id);
  }
  for (const auto& [target, id] : found) {
    if (!finish(target, id, *remote)) return false;
  }
  return true;
}

std::optional<std::string> CloudStep::commit() {
  out_ << "\n==> cloud: the commit\n" << std::flush;
  quiet(runner_, 120, {"git", "fetch", "-q", "origin"});
  const std::string remote = git_out({"rev-parse", "origin/main"});
  const std::string local = git_out({"rev-parse", "HEAD"});
  if (remote.empty()) {
    failed("no origin/main: is the remote there?");
    return std::nullopt;
  }
  if (local != remote) {
    out_ << std::format(
        "(GitHub's main is {}, here HEAD is {}: the cloud builds GitHub's; "
        "push to build yours)\n",
        remote.substr(0, 7), local.substr(0, 7));
  }
  if (!git_out({"status", "--porcelain", "--untracked-files=no"}).empty()) {
    out_ << "(uncommitted changes here are not in the cloud build)\n";
  }
  out_ << std::format("main = {} {}\n", remote.substr(0, 7),
                      git_out({"log", "-1", "--format=%s", remote}))
       << std::flush;
  return remote;
}

std::vector<CloudBuildRun> CloudStep::listed(const Target& target,
                                             const std::string& remote) {
  const Captured out = quiet(
      runner_, 60,
      {"gh", "run", "list", "--workflow", workflow(target), "--commit", remote,
       "--limit", "10", "--json", "databaseId,status,conclusion,displayTitle"});
  auto runs = rfl::json::read<std::vector<CloudBuildRun>>(
      out.out.empty() ? std::string("[]") : out.out);
  return runs ? runs_of(target, *runs) : std::vector<CloudBuildRun>{};
}

std::optional<std::string> CloudStep::run(const Target& target,
                                          const std::string& remote) {
  const std::string name = label(target) + ": the run";
  out_ << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  const auto going_or_good = [](const CloudBuildRun& run) {
    return run.conclusion.value_or("").empty() || run.conclusion == "success";
  };
  std::vector<CloudBuildRun> found;
  std::ranges::copy_if(listed(target, remote), std::back_inserter(found),
                       going_or_good);
  if (found.empty()) {
    // None yet, or only failed or cancelled ones: a new one.
    std::vector<std::string> argv = {
        "gh", "workflow", "run", workflow(target), "--ref", "main"};
    for (std::string& input : dispatch_inputs(target)) {
      argv.push_back(std::move(input));
    }
    const Captured started = quiet(runner_, 60, argv);
    if (!started.ok()) {
      failed("gh workflow run failed: " + trimmed(started.out));
      return std::nullopt;
    }
    for (int attempt = 0; attempt < 30 && found.empty(); ++attempt) {
      runner_.sleep(3);  // It takes a few seconds to be listed.
      for (const CloudBuildRun& listed_run : listed(target, remote)) {
        if (listed_run.conclusion.value_or("").empty()) {
          found.push_back(listed_run);
        }
      }
    }
    if (found.empty()) {
      failed(std::format(
          "the new run didn't show up; see `gh run list --workflow {}`",
          workflow(target)));
      return std::nullopt;
    }
  }
  const std::string id = std::to_string(found.front().databaseId);
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out_ << std::format("run {} ({})\n==> {}: {:.1f} s\n", id,
                      found.front().status, name, took.count())
       << std::flush;
  return id;
}

bool CloudStep::finish(const Target& target, const std::string& run_id,
                       const std::string& remote) {
  const std::string name = label(target);
  out_ << std::format("\n==> {}: the build\n", name) << std::flush;
  const int watched = watch(run_id);
  log(run_id, watched != 0);
  if (watched != 0) {
    return failed(std::format(
        "the cloud build failed (above; the whole log in {}/cloud-{}.log)",
        Runs::kLogs, run_id));
  }
  out_ << std::format("\n==> {}: download\n", name) << std::flush;
  const fs::path file = root_ / artifact_file(target);
  const fs::path folder = file.parent_path();
  std::error_code error;
  fs::remove_all(folder, error);
  fs::create_directories(folder, error);
  if (!quiet(runner_, 600,
             {"gh", "run", "download", run_id, "--name", artifact(target),
              "--dir", folder.string()})
           .ok()) {
    return failed(std::format("couldn't download {} of run {}",
                              artifact(target), run_id));
  }
  if (!fs::exists(file)) {
    return failed(
        std::format("no {} in the artifact", file.filename().string()));
  }
  // The version of the commit it built, for ready-apk/
  // (src/steps/readyapk.cpp).
  if (const std::string version = git_out({"show", remote + ":VERSION"});
      !version.empty()) {
    std::ofstream(root_ / target.build_dir / "VERSION") << version << '\n';
  }
  const double size_mb = static_cast<double>(fs::file_size(file, error)) / 1e6;
  if (target.is_termux()) {
    // The executable alone (build.sh): where run-termux.sh looks.
    if (!quiet(runner_, 300,
               {"tar", "-xzf", file.string(), "-C", folder.string()})
             .ok()) {
      return failed(std::format("couldn't unpack {}", file.string()));
    }
    out_ << std::format("{}/MediaPlayerApp ({:.1f} MB packed)\n",
                        target.build_dir, size_mb);
  } else {
    out_ << std::format("{} ({:.1f} MB, {})\n", artifact_file(target), size_mb,
                        target.debuggable ? "debug key" : "unsigned");
  }
  out_ << std::flush;
  return true;
}

int CloudStep::watch(const std::string& run_id) {
  // gh run watch, piped, prints the whole table again at every refresh; a
  // step's line is "  <mark> <name>": ✓ done, X failed, * running.
  static const std::regex step_line(R"(^ {2}(\S+) (.+)$)");
  std::map<std::string, std::string> marks;
  std::set<std::string> seen;
  auto started = std::chrono::steady_clock::now();
  constexpr int kInterval = 15;
  out_ << std::format("(every {} s, each step as it ends)\n", kInterval)
       << std::flush;
  const auto code = runner_.stream(
      {"gh", "run", "watch", run_id, "--exit-status", "--interval",
       std::to_string(kInterval)},
      [&](std::string_view piece) {
        std::string text(piece);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
          text.pop_back();
        }
        std::smatch match;
        if (std::regex_match(text, match, step_line)) {
          const std::string mark = match[1], name = match[2];
          if (marks[name] == mark) return;
          marks[name] = mark;
          if (mark == "*") return;  // Running or waiting: its end counts.
          const auto now = std::chrono::steady_clock::now();
          const std::chrono::duration<double> took = now - started;
          started = now;
          out_ << std::format("{} {} {} ({:.0f} s)\n", clock_now(), mark, name,
                              took.count())
               << std::flush;
          return;
        }
        if (trimmed(text).empty() ||
            text.starts_with("Refreshing run status") ||
            text.starts_with("Triggered via") || !seen.insert(text).second) {
          return;
        }
        out_ << text << '\n' << std::flush;
      });
  return code.value_or(127);
}

void CloudStep::log(const std::string& run_id, bool failed_run) {
  const fs::path logs = root_ / Runs::kLogs;
  std::error_code error;
  fs::create_directories(logs, error);
  const fs::path path = logs / std::format("cloud-{}.log", run_id);
  const Captured whole =
      quiet(runner_, 300, {"gh", "run", "view", run_id, "--log"});
  if (whole.ok()) {
    std::ofstream(path) << whole.out;
    out_ << std::format("the cloud's log: {}/cloud-{}.log ({} lines)\n",
                        Runs::kLogs, run_id, lines_of(whole.out).size());
  } else {
    out_ << std::format("no log for run {} yet: {}\n", run_id,
                        trimmed(whole.out).substr(0, 200));
  }
  if (failed_run) {
    constexpr std::size_t kTail = 60;
    const std::vector<std::string> lines = lines_of(
        quiet(runner_, 300, {"gh", "run", "view", run_id, "--log-failed"}).out);
    out_ << std::format("\n==> the failed steps (their last {} lines)\n",
                        kTail);
    for (std::size_t i = lines.size() > kTail ? lines.size() - kTail : 0;
         i < lines.size(); ++i) {
      out_ << "  " << lines[i] << '\n';
    }
  }
  out_ << std::flush;
}

}  // namespace maestro
