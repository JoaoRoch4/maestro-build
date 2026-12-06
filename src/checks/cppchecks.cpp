// SPDX-License-Identifier: BSD-3-Clause

#include "cppchecks.h"

#include <PCH.h>

#include "astdump.h"
#include "attributes.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A compile database entry, as CMake and cmake/clangd_database.py write it.
struct DatabaseEntry {
  std::string directory;
  std::string file;
  std::optional<std::vector<std::string>> arguments;
  std::optional<std::string> command;
};

// What state.json keeps per job.
struct KeptJson {
  std::string key;
  std::vector<std::string> found;
};

constexpr std::array<std::string_view, 4> kSources = {".c", ".cc", ".cpp",
                                                      ".cxx"};
constexpr std::array<std::string_view, 3> kHeaders = {".h", ".hh", ".hpp"};
constexpr int kCheckMemoryMb = 700;  // Per file at once (clang-tidy: 625).
constexpr int kReserveMb = 500;      // Left to Android: lmkd kills before.

std::string real_path(const fs::path& path) {
  std::error_code error;
  const fs::path resolved = fs::weakly_canonical(fs::absolute(path), error);
  return error ? path.string() : resolved.string();
}

bool ends_with_any(std::string_view text,
                   std::span<const std::string_view> ends) {
  return std::ranges::any_of(
      ends, [&](std::string_view end) { return text.ends_with(end); });
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// FNV-1a, 64 bits: a key that only has to change when its input does.
std::uint64_t fnv(std::uint64_t hash, std::string_view text) {
  for (const char c : text) {
    hash ^= static_cast<unsigned char>(c);
    hash *= 1099511628211ULL;
  }
  return hash;
}

std::vector<std::string> lines_of(std::string_view text) {
  std::vector<std::string> lines;
  for (auto line : std::views::split(text, '\n')) {
    lines.emplace_back(std::string_view(line));
  }
  return lines;
}

std::string trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

}  // namespace

std::vector<std::string> shell_split(std::string_view line) {
  std::vector<std::string> words;
  std::string word;
  bool in_word = false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '\'') {
      const auto end = line.find('\'', i + 1);
      word.append(line.substr(i + 1, end - i - 1));
      i = end == std::string_view::npos ? line.size() : end;
      in_word = true;
    } else if (c == '"') {
      for (++i; i < line.size() && line[i] != '"'; ++i) {
        if (line[i] == '\\' && i + 1 < line.size() &&
            std::string_view("\\\"$`").contains(line[i + 1])) {
          ++i;
        }
        word += line[i];
      }
      in_word = true;
    } else if (c == '\\' && i + 1 < line.size()) {
      word += line[++i];
      in_word = true;
    } else if (c == ' ' || c == '\t' || c == '\n') {
      if (in_word) words.push_back(std::move(word));
      word.clear();
      in_word = false;
    } else {
      word += c;
      in_word = true;
    }
  }
  if (in_word) words.push_back(std::move(word));
  return words;
}

std::vector<std::string> without_output(std::vector<std::string> args) {
  if (!args.empty()) {
    const std::string launcher = fs::path(args.front()).filename().string();
    if (launcher == "ccache" || launcher == "sccache") args.erase(args.begin());
  }
  std::vector<std::string> kept;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    if (arg == "-o" || arg == "-MT" || arg == "-MF" || arg == "-MQ") {
      ++i;  // And its value.
    } else if (arg != "-c" && arg != "-MD" && arg != "-MMD") {
      kept.push_back(arg);
    }
  }
  return kept;
}

std::expected<CheckSources, std::string> CheckSources::read(
    const fs::path& build_dir, const fs::path& source_dir,
    const fs::path& termux_home) {
  CheckSources sources;
  sources.build_dir_ = real_path(build_dir);
  sources.source_dir_ = real_path(source_dir);
  sources.src_ = sources.source_dir_ + "/src/";
  const fs::path clangd = fs::path(sources.build_dir_) / "clangd";
  sources.clangd_dir_ = fs::exists(clangd / "compile_commands.json")
                            ? clangd.string()
                            : sources.build_dir_;
  sources.database_ = sources.clangd_dir_ + "/compile_commands.json";
  const std::string json = read_file(sources.database_);
  auto entries = rfl::json::read<std::vector<DatabaseEntry>>(json);
  if (!entries) {
    return std::unexpected(std::format("{} doesn't read: {}", sources.database_,
                                       entries.error().what()));
  }
  for (const DatabaseEntry& entry : *entries) {
    const std::string path = real_path(fs::path(entry.directory) / entry.file);
    if (!path.starts_with(sources.src_) || !ends_with_any(path, kSources)) {
      continue;
    }
    std::vector<std::string> args =
        entry.arguments ? *entry.arguments
                        : shell_split(entry.command.value_or(""));
    sources.entries_[path] = {entry.directory, std::move(args)};
  }
  std::error_code error;
  for (fs::recursive_directory_iterator it(sources.src_, error), end;
       !error && it != end; it.increment(error)) {
    if (it->is_regular_file() && ends_with_any(it->path().string(), kHeaders)) {
      sources.headers_.push_back(it->path().string());
    }
  }
  std::ranges::sort(sources.headers_);
  sources.configs_ = {sources.source_dir_ + "/.clang-tidy",
                      sources.source_dir_ + "/.clangd", sources.database_};
  // The clang tools of the build's own compiler, when Termux keeps that
  // LLVM beside its own (~/llvm-<major>): Termux's clang-check 21 can't
  // read a clang 22's PCH (2026-12-03).
  std::optional<fs::path> newest;
  fs::file_time_type newest_time;
  for (fs::directory_iterator
           it(fs::path(sources.build_dir_) / "CMakeFiles", error),
       end;
       !error && it != end; it.increment(error)) {
    const fs::path made = it->path() / "CMakeCXXCompiler.cmake";
    std::error_code missing;
    const auto when = fs::last_write_time(made, missing);
    if (!missing && (!newest || when > newest_time)) {
      newest = made;
      newest_time = when;
    }
  }
  if (newest) {
    static const std::regex version(
        R"(set\(CMAKE_CXX_COMPILER_VERSION "(\d+)\.)");
    std::smatch found;
    const std::string text = read_file(*newest);
    if (std::regex_search(text, found, version)) {
      const fs::path bin =
          termux_home / std::format("llvm-{}", found[1].str()) / "bin";
      if (fs::is_directory(bin)) sources.llvm_bin_ = bin.string();
    }
  }
  return sources;
}

std::string CheckSources::tool(std::string_view name) const {
  return llvm_bin_.empty() ? std::string(name)
                           : (fs::path(llvm_bin_) / name).string();
}

std::string CheckSources::rel(const std::string& path) const {
  return fs::path(path).lexically_relative(source_dir_).string();
}

void CheckSources::follow(const std::string& path,
                          std::set<std::string>& seen) {
  if (!includes_.contains(path)) {
    static const std::regex include(R"re(^\s*#\s*include\s*"([^"]+)")re");
    std::vector<std::string> found;
    for (const std::string& line : lines_of(read_file(path))) {
      std::smatch name;
      if (!std::regex_search(line, name, include)) continue;
      for (const fs::path& base :
           {fs::path(path).parent_path(), fs::path(src_)}) {
        const fs::path candidate = (base / name[1].str()).lexically_normal();
        if (fs::exists(candidate)) {
          found.push_back(candidate.string());
          break;
        }
      }
    }
    includes_[path] = std::move(found);
  }
  for (const std::string& header : includes_[path]) {
    if (seen.insert(header).second) follow(header, seen);
  }
}

std::set<std::string> CheckSources::includes(const std::string& path) {
  std::set<std::string> seen;
  follow(path, seen);
  return seen;
}

std::string CheckSources::key(const CheckJob& job) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const std::string& word : job.command) hash = fnv(hash, word + '\0');
  std::vector<std::string> inputs = {job.path};
  for (const std::string& header : includes(job.path)) inputs.push_back(header);
  inputs.insert(inputs.end(), configs_.begin(), configs_.end());
  for (const std::string& item : inputs) {
    std::error_code error;
    const auto when = fs::last_write_time(item, error);
    // libc++'s file_clock counts in a __int128 rep, which to_string has no
    // overload for (libstdc++'s is int64_t): nanoseconds are 64-bit in both.
    const auto stamp = std::chrono::duration_cast<std::chrono::nanoseconds>(
        when.time_since_epoch());
    hash = fnv(hash, std::format("{}:{}\n", item,
                                 error ? std::string("-")
                                       : std::to_string(stamp.count())));
  }
  return std::format("{:016x}", hash);
}

std::vector<CheckJob> CheckSources::jobs(
    bool check, const std::vector<std::string>& outputs) const {
  const std::string lint_dir = build_dir_ + "/lint";
  std::vector<CheckJob> work;
  const auto clangd_check = [&](const std::string& path,
                                const std::string& cwd) {
    return CheckJob{
        "clangd",
        path,
        {tool("clangd"), "--check=" + path, "--check-locations=false",
         "--compile-commands-dir=" + clangd_dir_},
        cwd,
        {}};
  };
  for (const auto& [path, entry] : entries_) {
    const auto& [directory, args] = entry;
    if (check) {
      work.push_back(clangd_check(path, directory));
      // Without clang-analyzer-*: clang-check --analyze below runs it, and
      // ignores NOLINT; twice cost about a third of the checks' time.
      work.push_back({"clang-tidy",
                      path,
                      {tool("clang-tidy"), "--quiet",
                       "--checks=-clang-analyzer-*", "-p", clangd_dir_, path},
                      directory,
                      {}});
      // The analyzer's report as text: no .plist files.
      work.push_back(
          {"clang-check",
           path,
           {tool("clang-check"), "--analyze", "-p", clangd_dir_,
            "--extra-arg=-Xclang", "--extra-arg=-analyzer-output=text", path},
           {},
           {}});
    }
    const std::vector<std::string> compile = without_output(args);
    for (const std::string& kind : outputs) {
      std::vector<std::string> command;
      std::string_view extension;
      for (const auto& [name, ext] : kCheckOutputs) {
        if (name == kind) extension = ext;
      }
      if (kind == "ast") {
        command = {tool("clang-check"),
                   "--ast-dump",
                   "-p",
                   clangd_dir_,
                   "--extra-arg=-fno-color-diagnostics",
                   path};
      } else {
        command = compile;
        for (const char* extra :
             kind == "ir"
                 ? std::vector<const char*>{"-S", "-emit-llvm", "-o", "-"}
                 : std::vector<const char*>{"-S", "-fno-lto", "-o", "-"}) {
          command.emplace_back(extra);
        }
      }
      work.push_back(
          {kind, path, std::move(command), directory,
           std::format("{}/{}/{}{}", lint_dir, kind, rel(path), extension)});
    }
  }
  if (check) {
    for (const std::string& header : headers_) {
      work.push_back(clangd_check(header, source_dir_));
    }
  }
  return work;
}

std::vector<std::string> CheckSources::findings(
    const std::string& kind, int code, const std::string& printed) const {
  std::vector<std::string> found;
  if (kind == "clangd") {
    // "E[12:34:56.789] [unused-includes] Line 23: …", and IncludeCleaner's
    // "Failed to get an entry".
    static const std::regex finding(
        R"(^E\[[^\]]*\] (\[[^\]]+\] Line \d+:.*|.*Failed to get an entry.*)$)");
    for (const std::string& line : lines_of(printed)) {
      std::smatch match;
      if (std::regex_match(line, match, finding)) found.push_back(match[1]);
    }
  } else if (kind == "clang-tidy" || kind == "clang-check") {
    // "path:line:col: warning: … [check]", only the project's own files.
    static const std::regex finding(R"(^\S+?:\d+:\d+: (?:warning|error): .*$)");
    for (const std::string& line : lines_of(printed)) {
      if (!std::regex_match(line, finding)) continue;
      const std::string file = line.substr(0, line.find(':'));
      if (!line.starts_with('/') ||
          fs::path(file).lexically_normal().string().starts_with(src_)) {
        found.push_back(line);
      }
    }
  } else {  // ast, ir, asm: an output, made or not.
    if (code == 0) return {};
    return {std::format("{} failed:\n{}", kind, trimmed(printed))};
  }
  if (code != 0 && found.empty()) {
    found.push_back(std::format("{} exited with {}", kind, code));
  }
  return found;
}

int check_jobs(int free_mb) {
  return std::clamp((free_mb - kReserveMb) / kCheckMemoryMb, 1, kCheckJobs);
}

CppChecks::CppChecks(Runner& runner, CheckSources sources, bool check,
                     std::vector<std::string> outputs,
                     std::vector<std::string> only, bool only_checks)
    : runner_(runner),
      sources_(std::move(sources)),
      check_(check),
      outputs_(std::move(outputs)),
      only_(std::move(only)),
      only_checks_(only_checks),
      state_path_(fs::path(sources_.build_dir()) / "lint/state.json") {
  if (auto read = rfl::json::read<std::map<std::string, KeptJson>>(
          read_file(state_path_))) {
    for (auto& [name, kept] : *read) {
      state_[name] = {std::move(kept.key), std::move(kept.found)};
    }
  }
}

bool CppChecks::wanted(const CheckJob& job) const {
  const bool narrowed = !job.output.empty() || only_checks_;
  return only_.empty() || !narrowed ||
         std::ranges::any_of(only_, [&](const std::string& text) {
           return job.path.contains(text);
         });
}

void CppChecks::save() {
  std::map<std::string, KeptJson> json;
  for (const auto& [name, kept] : state_) json[name] = {kept.key, kept.found};
  std::error_code error;
  fs::create_directories(state_path_.parent_path(), error);
  const fs::path part = state_path_.string() + ".part";
  std::ofstream(part) << rfl::json::write(json);
  fs::rename(part, state_path_, error);
}

std::pair<int, std::string> CppChecks::one(const CheckJob& job) {
  std::error_code error;
  fs::path scratch;
  std::string cwd = job.cwd;
  if (cwd.empty()) {
    static std::atomic<int> count = 0;
    scratch = fs::temp_directory_path() /
              std::format("maestro-check-{}-{}", getpid(), count++);
    fs::create_directories(scratch, error);
    cwd = scratch.string();
  }
  std::vector<std::string> argv = {"env", "-C", cwd};
  std::string part;
  if (!job.output.empty()) {
    // Its stdout to the output's .part; what it prints is its stderr.
    fs::create_directories(fs::path(job.output).parent_path(), error);
    part = job.output + ".part";
    argv.insert(argv.end(), {"sh", "-c", "exec \"$@\" > \"$0\"", part});
  }
  argv.insert(argv.end(), job.command.begin(), job.command.end());
  const auto done = runner_.capture(argv);
  if (!scratch.empty()) fs::remove_all(scratch, error);
  const Captured result = done ? *done : Captured{127, done.error()};
  if (!part.empty()) {
    if (result.ok() && job.kind == "ast") {
      // Its own declarations, readable (AstDump), not clang's raw dump.
      std::ifstream dump(part);
      std::ofstream out(job.output);
      AstDump(job.path, fs::current_path(error)).filter(dump, out);
      fs::remove(part, error);
    } else if (result.ok()) {
      fs::rename(part, job.output, error);
    } else {
      fs::remove(part, error);
    }
  }
  return {result.code, result.out};
}

std::optional<int> CppChecks::run(int jobs, int free_mb, std::ostream& out) {
  std::map<std::string, std::vector<std::string>> results;
  std::vector<std::tuple<std::string, CheckJob, std::string>> todo;
  int wanted_count = 0;
  for (CheckJob& job : sources_.jobs(check_, outputs_)) {
    if (!wanted(job)) continue;
    ++wanted_count;
    const std::string name = job.kind + ":" + sources_.rel(job.path);
    const std::string key = sources_.key(job);
    const auto kept = state_.find(name);
    if (kept != state_.end() && kept->second.key == key &&
        (job.output.empty() || fs::exists(job.output))) {
      results[name] = kept->second.found;
    } else {
      todo.emplace_back(name, std::move(job), key);
    }
  }
  out << std::format(
             "checks: {} to do, {} unchanged, {} at once ({} MB free)\n",
             todo.size(), wanted_count - static_cast<int>(todo.size()), jobs,
             free_mb)
      << std::flush;
  Mutex lock;
  std::atomic<std::size_t> next = 0;
  std::atomic<bool> stopped = false;
  std::size_t done = 0;
  {
    std::vector<std::jthread> workers;
    for (int i = 0; i < std::max(1, jobs); ++i) {
      workers.emplace_back([&] {
        for (std::size_t at = next++; at < todo.size() && !stopped;
             at = next++) {
          const auto& [name, job, key] = todo[at];
          const auto [code, printed] = one(job);
          // Ended by a signal (the run stopping, or lmkd): no result to
          // keep, and nothing more starts.
          if (code >= 128 && code != 255) {
            stopped = true;
            return;
          }
          std::vector<std::string> found =
              sources_.findings(job.kind, code, printed);
          const MutexLock guard(lock);
          state_[name] = {key, found};
          save();
          out << std::format("[{}/{}] {}: {}\n", ++done, todo.size(), name,
                             found.empty()
                                 ? std::string("ok")
                                 : std::format("{} found", found.size()))
              << std::flush;
          results[name] = std::move(found);
        }
      });
    }
  }
  if (stopped) {
    out << "\nmaestro: the checks were stopped\n" << std::flush;
    return std::nullopt;
  }
  std::map<std::string, int> total;
  for (const auto& [name, found] : results) {
    if (found.empty()) continue;
    total[name.substr(0, name.find(':'))] += static_cast<int>(found.size());
    out << std::format("\n{}:\n", name);
    for (const std::string& line : found) out << "  " << line << '\n';
  }
  std::string summary;
  int count = 0;
  for (const auto& [kind, n] : total) {
    summary += std::format("{}{} {}", summary.empty() ? "" : ", ", kind, n);
    count += n;
  }
  out << std::format("\nchecks: {}\n",
                     summary.empty() ? "nothing found" : summary);
  for (const std::string& kind : outputs_) {
    out << std::format("  {}: {}/lint/{}/src\n", kind, sources_.build_dir(),
                       kind);
  }
  out << std::flush;
  return count;
}

}  // namespace maestro
