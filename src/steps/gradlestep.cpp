// SPDX-License-Identifier: BSD-3-Clause

#include "gradlestep.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A Maven coordinate in android/build.gradle.kts: classpath, implementation,
// api, platform(...). Kotlin names a configuration by string when the plugin
// comes from buildscript ("implementation"("g:a:v")); Groovy's bare form
// (implementation 'g:a:v', until 0.0.1) still matches.
const std::regex kMavenLine(
    R"re((?:^|\n)\s*["']?(classpath|implementation|api)["']?)re"
    R"re(\s*\(?\s*(?:platform\()?['"]([^'"\s]+:[^'"\s]+)['"])re");

const std::regex kRepository(
    R"re((?:^|\n)\s*(google\(\)|mavenCentral\(\)|maven\s*\{[^}]*\}))re");

// Gradle ran in the build: its last line.
const std::regex kGradleDone(R"(^BUILD (SUCCESSFUL|FAILED) in )");

// What Gradle says of itself in the build's output, worth repeating at the
// end: the daemon it used, the configuration it reused, the time, the tasks.
const std::regex kGradleSaid(
    R"(Gradle Daemon|Daemons? could not be reused|configuration cache|)"
    R"(^BUILD (SUCCESSFUL|FAILED)|actionable tasks)");

// A task in Gradle's plain output, with its outcome when it didn't run.
const std::regex kTaskLine(
    R"(^> Task (\S+)(?: (UP-TO-DATE|FROM-CACHE|NO-SOURCE|SKIPPED))?\s*$)");

// A line of a Gradle daemon's log: its time (UTC), level, logger and text.
const std::regex kDaemonLine(
    R"(^(\d{4}-\d\d-\d\dT[\d:.]+[+-]\d{4}) \[(\w+)\] \[[\w.$]+\] (.*)$)");

std::string read_text(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

std::string trim(std::string_view text) {
  const auto blank = [](unsigned char c) { return std::isspace(c) != 0; };
  while (!text.empty() && blank(text.front())) text.remove_prefix(1);
  while (!text.empty() && blank(text.back())) text.remove_suffix(1);
  return std::string(text);
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(std::move(line));
  }
  return lines;
}

std::string lower(std::string text) {
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return text;
}

std::string clock_time(std::chrono::system_clock::time_point when) {
  const std::time_t seconds = std::chrono::system_clock::to_time_t(when);
  std::tm local{};
  localtime_r(&seconds, &local);
  std::array<char, 16> text{};
  std::strftime(text.data(), text.size(), "%H:%M:%S", &local);
  return text.data();
}

// The step's header and its time, as common.py's step() prints them.
template <typename Body>
void timed_step(std::ostream& out, std::string_view name, Body body) {
  out << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  body();
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out << std::format("==> {}: {:.1f} s\n", name, took.count()) << std::flush;
}

}  // namespace

GradleStep::GradleStep(Runner& runner, fs::path root, fs::path build_dir,
                       fs::path gradle_home)
    : runner_(runner),
      root_(std::move(root)),
      android_build_(root_ / build_dir / "android-build"),
      gradle_home_(std::move(gradle_home)) {}

std::map<std::string, std::string> GradleStep::properties(
    const fs::path& path) {
  std::map<std::string, std::string> pairs;
  for (const std::string& raw : lines_of(read_text(path))) {
    const std::string line = trim(raw);
    if (line.empty() || line.starts_with('#') || line.starts_with('!')) {
      continue;
    }
    const auto equals = line.find('=');
    if (equals == std::string::npos) continue;
    pairs[trim(std::string_view(line).substr(0, equals))] =
        trim(std::string_view(line).substr(equals + 1));
  }
  return pairs;
}

void GradleStep::report(std::ostream& out, bool verbose) const {
  timed_step(out, "java", [&] {
    const char* home = std::getenv("JAVA_HOME");
    const std::string java_home = home != nullptr ? home : "";
    const std::string java = java_home.empty()
                                 ? "java"
                                 : (fs::path(java_home) / "bin/java").string();
    out << std::format("JAVA_HOME={}\n", java_home.empty()
                                             ? "(unset: the default java)"
                                             : java_home);
    if (auto said = runner_.capture({java, "-version"})) {
      for (const std::string& line : lines_of(trim(said->out))) {
        out << "  " << line << '\n';
      }
    }
    auto wrapper =
        properties(root_ / "android/gradle/wrapper/gradle-wrapper.properties");
    std::string url = wrapper["distributionUrl"];
    for (std::size_t at = url.find("\\:"); at != std::string::npos;
         at = url.find("\\:", at)) {
      url.erase(at, 1);
    }
    const std::string name = url.substr(url.rfind('/') + 1);
    out << std::format("gradle: {}\n", name.empty() ? "(no wrapper)" : name);
    const std::string gradle_file = read_text(root_ / kGradleFile);
    std::set<std::string> repositories;
    for (std::sregex_iterator
             found(gradle_file.begin(), gradle_file.end(), kRepository),
         end;
         found != end; ++found) {
      repositories.insert((*found)[1]);
    }
    std::string joined;
    for (const std::string& repository : repositories) {
      joined += (joined.empty() ? "" : ", ") + repository;
    }
    out << std::format("maven repositories: {}\n",
                       joined.empty() ? "(none)" : joined);
    for (std::sregex_iterator
             found(gradle_file.begin(), gradle_file.end(), kMavenLine),
         end;
         found != end; ++found) {
      out << std::format("  {:<14} {}\n", (*found)[1].str(), (*found)[2].str());
    }
    const auto project = properties(android_build_ / "gradle.properties");
    const auto user = properties(gradle_home_ / "gradle.properties");
    out << "gradle settings (~/.gradle wins over the project's):\n";
    for (const std::string_view key : kGradleKeys) {
      const std::string name_of(key);
      if (const auto it = user.find(name_of); it != user.end()) {
        out << std::format("  {}={}  (~/.gradle)\n", key, it->second);
      } else if (const auto it2 = project.find(name_of); it2 != project.end()) {
        out << std::format("  {}={}  (project)\n", key, it2->second);
      }
    }
    if (verbose) {
      const char* options = std::getenv("GRADLE_OPTS");
      out << std::format("GRADLE_OPTS={}\n", options != nullptr ? options : "");
    }
  });
}

std::optional<std::chrono::system_clock::time_point> GradleStep::daemon_time(
    std::string_view text) {
  // 2026-12-05T12:00:00.123-0400: the fraction optional, the offset always.
  int year = 0, month = 0, day = 0, hour = 0, minute = 0;
  double second = 0;
  char sign = 0;
  int offset = 0;
  const std::string copy(text);
  if (std::sscanf(copy.c_str(), "%4d-%2d-%2dT%2d:%2d:%lf%c%4d", &year, &month,
                  &day, &hour, &minute, &second, &sign, &offset) != 8 ||
      (sign != '+' && sign != '-')) {
    return std::nullopt;
  }
  using namespace std::chrono;
  const year_month_day date{std::chrono::year(year),
                            std::chrono::month(static_cast<unsigned>(month)),
                            std::chrono::day(static_cast<unsigned>(day))};
  if (!date.ok()) return std::nullopt;
  const minutes shift = hours(offset / 100) + minutes(offset % 100);
  const auto local =
      sys_days(date) + hours(hour) + minutes(minute) +
      duration_cast<system_clock::duration>(duration<double>(second));
  return time_point_cast<system_clock::duration>(sign == '+' ? local - shift
                                                             : local + shift);
}

std::optional<fs::path> GradleStep::newest_daemon_log() const {
  std::optional<std::pair<fs::file_time_type, fs::path>> newest;
  std::error_code error;
  for (fs::directory_iterator version(gradle_home_ / "daemon", error), end;
       !error && version != end; version.increment(error)) {
    std::error_code inner;
    for (fs::directory_iterator log(version->path(), inner), stop;
         !inner && log != stop; log.increment(inner)) {
      const std::string name = log->path().filename().string();
      if (!name.starts_with("daemon-") || !name.ends_with(".out.log")) {
        continue;
      }
      std::error_code when;
      const auto changed = fs::last_write_time(log->path(), when);
      if (!newest || changed > newest->first) {
        newest.emplace(changed, log->path());
      }
    }
  }
  if (!newest) return std::nullopt;
  return newest->second;
}

void GradleStep::summary(std::ostream& out,
                         const std::vector<std::string>& lines,
                         std::chrono::system_clock::time_point since,
                         const ApkOutput* output, int shown) const {
  timed_step(out, "gradle and java", [&] {
    if (std::ranges::none_of(lines, [](const std::string& line) {
          return std::regex_search(line, kGradleDone);
        })) {
      out << "  Gradle didn't run: the APK was up to date (nothing changed "
             "since its last build)\n";
      return;
    }
    std::map<std::string, int> outcomes;
    std::vector<std::string> ran;
    for (const std::string& line : lines) {
      std::smatch found;
      const std::string text = trim(line);
      if (!std::regex_match(text, found, kTaskLine)) continue;
      const std::string outcome =
          found[2].matched ? found[2].str() : std::string("EXECUTED");
      ++outcomes[outcome];
      if (!found[2].matched) ran.push_back(found[1]);
    }
    for (const std::string& line : lines) {
      if (std::regex_search(line, kGradleSaid)) {
        out << "  " << trim(line) << '\n';
      }
    }
    if (!outcomes.empty()) {
      std::string text;
      for (const auto& [outcome, count] : outcomes) {
        text += std::format("{}{} {}", text.empty() ? "" : ", ", count,
                            lower(outcome));
      }
      out << "  tasks: " << text << '\n';
    }
    if (!ran.empty()) {
      std::string joined;
      for (const std::string& task : ran)
        joined += (joined.empty() ? "" : " ") + task;
      out << "  ran: " << joined << '\n';
    }
    const std::optional<fs::path> log = newest_daemon_log();
    std::error_code error;
    const bool fresh =
        // file_clock::to_sys, not std::chrono::clock_cast: Termux's libc++
        // 21 lacks clock_cast (libstdc++ has it).
        log && fs::file_time_type::clock::to_sys(
                   fs::last_write_time(*log, error)) >= since;
    if (!fresh) {
      out << "  (no daemon log written during this build)\n";
    } else {
      out << std::format("daemon (the JVM): {}\n", log->string());
      std::vector<std::string> whole;  // Every level, for the java log.
      std::vector<std::string> said;   // Without DEBUG, for the screen.
      bool keep = false;
      for (const std::string& line : lines_of(read_text(*log))) {
        std::smatch found;
        if (!std::regex_match(line, found, kDaemonLine)) {
          // A stack trace's or a message's next line: its line's.
          if (keep) whole.push_back(line);
          continue;
        }
        const auto when = daemon_time(found[1].str());
        keep = when && *when >= since;
        if (!keep) continue;
        whole.push_back(line);
        if (found[2] != "DEBUG") {
          said.push_back(std::format("  {} {} {}", clock_time(*when),
                                     found[2].str(), found[3].str()));
        }
      }
      const auto first = said.size() > static_cast<std::size_t>(shown)
                             ? said.size() - static_cast<std::size_t>(shown)
                             : 0;
      for (std::size_t i = first; i < said.size(); ++i) {
        out << said[i].substr(0, 300) << '\n';
      }
      if (first > 0) {
        out << std::format("  ({} earlier lines in the java log)\n", first);
      }
      if (output != nullptr && !whole.empty()) {
        std::ofstream java(output->java_path(), std::ios::trunc);
        for (const std::string& line : whole) java << line << '\n';
      }
    }
    if (output != nullptr) {
      out << std::format("gradle's log (info level): {}\n",
                         output->path().string());
      if (fs::exists(output->java_path(), error)) {
        out << std::format("java's log (the daemon, every level): {}\n",
                           output->java_path().string());
      }
    }
  });
}

void GradleStep::daemon_tail(std::ostream& out, int lines) const {
  const std::optional<fs::path> log = newest_daemon_log();
  if (!log) return;
  const std::vector<std::string> all = lines_of(read_text(*log));
  out << std::format("\n==> {} (its last {} lines)\n", log->string(), lines);
  const std::size_t first = all.size() > static_cast<std::size_t>(lines)
                                ? all.size() - static_cast<std::size_t>(lines)
                                : 0;
  for (std::size_t i = first; i < all.size(); ++i)
    out << "  " << all[i] << '\n';
}

std::vector<std::string> GradleStep::gradlew(
    std::initializer_list<std::string> args) const {
  std::vector<std::string> argv = {"env", "-C", android_build_.string(),
                                   "./gradlew"};
  argv.insert(argv.end(), args);
  return argv;
}

bool GradleStep::maven_tree(std::ostream& out, std::string_view preset) const {
  const fs::path file = root_ / "logs" / std::format("maven-{}.txt", preset);
  bool ok = false;
  timed_step(out, "maven (resolved libraries)", [&] {
    std::string text;
    auto code = runner_.stream(
        gradlew({"-q", "--no-configuration-cache", "dependencies",
                 "--configuration", "releaseRuntimeClasspath"}),
        [&](std::string_view line) {
          text += line;
          if (line.starts_with("+--- ") || line.starts_with("\\--- ")) {
            out << line << std::flush;
          }
        });
    std::error_code error;
    fs::create_directories(file.parent_path(), error);
    std::ofstream(file, std::ios::trunc) << text;
    out << std::format("the whole tree: {}\n", file.string());
    ok = code && *code == 0;
  });
  return ok;
}

void GradleStep::stop(std::ostream& out) const {
  std::error_code error;
  if (!fs::exists(android_build_ / "gradlew", error)) return;
  // Not timed out as gradle.py's 2 minutes: Runner has no timeout yet.
  auto done = runner_.capture(gradlew({"--stop"}));
  if (!done) {
    out << std::format("gradle: --stop didn't start: {}\n", done.error());
    return;
  }
  const std::vector<std::string> said = lines_of(trim(done->out));
  out << std::format(
      "gradle: {}\n",
      said.empty() ? std::format("--stop gave {}", done->code) : said.back());
}

}  // namespace maestro
