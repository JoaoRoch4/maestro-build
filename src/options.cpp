// SPDX-License-Identifier: BSD-3-Clause

#include "options.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <format>
#include <utility>

namespace maestro {

namespace {

using enum Stage;

// cli.py's make_parser(), option by option, -h first as argparse adds it.
// The labels are the menu's: one short line, cli.py's help says the rest.
constexpr auto kOptions = std::to_array<OptionSpec>({
    {'h', "help", "", false, "", "show every option and stop", kOne},
    {'t', "termux", "", false, "", "build for Termux:X11 instead of the APK",
     kOne},
    {'x', "max-optimization", "", false, "", "ThinLTO and -O3 (build-max/)",
     kOne},
    {'c', "clean", "", false, "", "delete the build dir first", kOne},
    {'n', "no-install", "", false, "", "stop after signing the APK", kOne},
    {'r', "no-run", "", false, "", "don't open the app after installing", kOne},
    {'l', "log", "", false, "", "follow the app's log after opening it", kOne},
    {'b', "no-boost", "", false, "", "no boost while building", kOne},
    {'w', "browsers-on", "", false, "", "the browsers and YouTube left running",
     kThree},
    {'M', "free-memory", "", false, "", "close the background apps first",
     kThree},
    {'u', "unfreeze", "", false, "", "only undo a dead run's boost", kThree},
    {'f', "force", "", false, "", "build even when the phone is hot", kOne},
    {'p', "preview", "", false, "", "live QML preview on Termux:X11", kOne},
    {'g', "cloud", "", false, "", "GitHub Actions builds, the phone signs",
     kTwo},
    {'P', "port", "", true, "PORT", "the wireless debugging port", kOne},
    {'C', "check", "", false, "", "the checks after the build", kTwo},
    {'N', "no-check", "", false, "", "with check-only: the outputs alone",
     kTwo},
    {'a', "ast", "", false, "", "each source's AST as text", kTwo},
    {'i', "ir", "", false, "", "each source's LLVM IR", kTwo},
    {'s', "asm", "", false, "", "each source's assembly", kTwo},
    {'d', "doc", "", false, "", "the C++ API by Doxygen", kTwo},
    {'j', "jobs", "", true, "N", "jobs at once (default: by free memory)",
     kOne},
    {'o', "only", "", true, "TEXT", "only the files whose path holds TEXT",
     kTwo},
    {'k', "check-only", "", false, "", "only the checks, no build", kTwo},
    {'v', "verbose", "", false, "", "Gradle at info, the Maven tree", kTwo},
    {'e', "usage", "", false, "", "show examples and every letter", kOne},
    {'B', "background", "no-tail", false, "", "give the terminal back at once",
     kOne},
    {'L', "log-file", "", true, "FILE", "the run's log there", kOne},
    {'D', "debuggable", "", false, "", "the debuggable APK (Debug)", kOne},
    {'X', "rel-with-deb-info", "", false, "",
     "the debuggable APK (RelWithDebInfo)", kOne},
    {'A', "all", "", false, "", "every version: the app, -D's and -X's", kOne},
    {'O', "opt-off", "", false, "", "with all: the app at its plain preset",
     kOne},
    {'K', "stop", "", false, "", "stop the newest run", kOne},
    {'T', "tail", "", false, "", "follow the newest run's log", kOne},
    {'E', "elf", "", false, "", "compile buildApk.py into an ELF", kNotHere},
    {'W', "exe", "", false, "", "compile buildApk.py into an .exe", kNotHere},
    {'\0', "native-rerun", "", false, "", "", kHidden},
    {'\0', "run-log", "", true, "", "", kHidden},
});

// "-1" and "-.5" are values, not options: argparse takes them as arguments
// when no option of the parser looks like a number (none of cli.py's does).
bool looks_negative_number(std::string_view text) {
  if (text.size() < 2 || text[0] != '-') return false;
  text.remove_prefix(1);
  bool digits = false;
  bool point = false;
  for (char c : text) {
    if (c >= '0' && c <= '9') {
      digits = true;
    } else if (c == '.' && !point) {
      point = true;
    } else {
      return false;
    }
  }
  return digits;
}

bool looks_like_option(std::string_view text) {
  return text.size() > 1 && text[0] == '-' && !looks_negative_number(text);
}

// Python's repr() of a str, for argparse's "invalid int value: 'x'".
std::string py_repr(std::string_view text) {
  const bool double_quotes = text.contains('\'') && !text.contains('"');
  const char quote = double_quotes ? '"' : '\'';
  std::string out(1, quote);
  for (char c : text) {
    if (c == '\\' || c == quote) out += '\\';
    out += c;
  }
  out += quote;
  return out;
}

// int(text) as argparse's type=int takes it: blanks around, a sign, digits
// with single underscores between them.
std::optional<int> python_int(std::string_view text) {
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  bool negative = false;
  if (!text.empty() && (text.front() == '+' || text.front() == '-')) {
    negative = text.front() == '-';
    text.remove_prefix(1);
  }
  std::string digits;
  char previous = '_';
  for (char c : text) {
    if (c == '_' && previous != '_') {
      previous = c;
      continue;
    }
    if (c < '0' || c > '9') return std::nullopt;
    digits += c;
    previous = c;
  }
  if (digits.empty() || previous == '_') return std::nullopt;
  int value = 0;
  auto [end, error] =
      std::from_chars(digits.data(), digits.data() + digits.size(), value);
  if (error != std::errc{} || end != digits.data() + digits.size()) {
    return std::nullopt;
  }
  return negative ? -value : value;
}

// The options whose long name (or alias) starts with prefix, each once, in
// the table's order; exact holds the one named whole, if any.
struct Lookup {
  const OptionSpec* exact = nullptr;
  std::vector<std::pair<const OptionSpec*, std::string_view>> prefixed;
};

Lookup look_up(std::string_view prefix, bool with_hidden) {
  Lookup found;
  for (const OptionSpec& spec : kOptions) {
    if (spec.stage == kHidden && !with_hidden) continue;
    for (std::string_view name : {spec.name, spec.alias}) {
      if (name.empty()) continue;
      if (name == prefix) found.exact = &spec;
      if (name.starts_with(prefix)) found.prefixed.emplace_back(&spec, name);
    }
  }
  return found;
}

class Parser {
 public:
  explicit Parser(std::span<const std::string> args) : args_(args) {}

  std::expected<Options, std::string> run() {
    while (index_ < args_.size()) {
      const std::string& arg = args_[index_++];
      std::optional<std::string> error;
      if (arg == "--") {
        // Positionals follow; cli.py takes none.
        while (index_ < args_.size()) unknown_.push_back(args_[index_++]);
      } else if (arg.starts_with("--")) {
        error = long_option(arg);
      } else if (looks_like_option(arg)) {
        error = letters(arg);
      } else {
        error = word(arg);
      }
      if (error) return std::unexpected(*error);
    }
    if (!unknown_.empty()) {
      std::string message = "unrecognized arguments:";
      for (const std::string& arg : unknown_) message += " " + arg;
      return std::unexpected(message);
    }
    return options_;
  }

 private:
  // --name, --name=value or --name value, the name whole or by a prefix.
  std::optional<std::string> long_option(const std::string& arg) {
    std::string_view name = std::string_view(arg).substr(2);
    std::optional<std::string> explicit_value;
    if (auto equals = name.find('='); equals != std::string_view::npos) {
      explicit_value = std::string(name.substr(equals + 1));
      name = name.substr(0, equals);
    }
    auto spec = resolve(name, "--", /*with_hidden=*/true);
    if (!spec) return std::move(spec.error());
    if (*spec == nullptr) {
      unknown_.push_back(arg);
      return std::nullopt;
    }
    return take(**spec, explicit_value, /*word=*/false);
  }

  // -x, -xka, -xj2, -o TEXT: each letter in turn; the first that takes a
  // value takes the rest of the token, or the next argument.
  std::optional<std::string> letters(const std::string& arg) {
    std::string_view rest = std::string_view(arg).substr(1);
    if (find_letter(rest[0]) == nullptr) {
      unknown_.push_back(arg);
      return std::nullopt;
    }
    // Each letter is known: the first was looked up above, the next ones at
    // the end of the turn before.
    while (!rest.empty()) {
      const OptionSpec* spec = find_letter(rest[0]);
      rest.remove_prefix(1);
      if (spec->takes_value) {
        std::optional<std::string> value;
        if (!rest.empty()) {
          value = std::string(rest.starts_with('=') ? rest.substr(1) : rest);
        }
        return take(*spec, value, /*word=*/false);
      }
      if (!rest.empty() && find_letter(rest[0]) == nullptr) {
        return std::format("argument {}: ignored explicit argument {}",
                           display_name(*spec), py_repr(rest));
      }
      set_flag(*spec);
    }
    return std::nullopt;
  }

  // max, log, jobs 3, port=5555: a long name without its dashes.
  std::optional<std::string> word(const std::string& arg) {
    std::string_view name = arg;
    std::optional<std::string> explicit_value;
    if (auto equals = name.find('='); equals != std::string_view::npos) {
      explicit_value = std::string(name.substr(equals + 1));
      name = name.substr(0, equals);
    }
    auto spec = resolve(name, "", /*with_hidden=*/false);
    if (!spec) return std::move(spec.error());
    if (*spec == nullptr) {
      unknown_.push_back(arg);
      return std::nullopt;
    }
    return take(**spec, explicit_value, /*word=*/true);
  }

  // The option a name means: whole, else the only one it starts; nullptr
  // when none (an unrecognized argument), an error when several.
  static std::expected<const OptionSpec*, std::string> resolve(
      std::string_view name, std::string_view dashes, bool with_hidden) {
    if (name.empty()) return nullptr;
    Lookup found = look_up(name, with_hidden);
    if (found.exact != nullptr) return found.exact;
    if (found.prefixed.size() == 1) return found.prefixed.front().first;
    if (found.prefixed.empty()) return nullptr;
    std::string matches;
    for (const auto& [spec, matched] : found.prefixed) {
      if (!matches.empty()) matches += ", ";
      matches += std::format("{}{}", dashes, matched);
    }
    return std::unexpected(std::format("ambiguous option: {}{} could match {}",
                                       dashes, name, matches));
  }

  static const OptionSpec* find_letter(char letter) {
    for (const OptionSpec& spec : kOptions) {
      if (spec.letter != '\0' && spec.letter == letter) return &spec;
    }
    return nullptr;
  }

  // The option, with the value given inline (explicit), else the next
  // argument for one that takes a value. A word's value is the next word as
  // it is; after a dash, argparse refuses one that looks like an option.
  std::optional<std::string> take(const OptionSpec& spec,
                                  std::optional<std::string> explicit_value,
                                  bool word) {
    if (!spec.takes_value) {
      if (explicit_value) {
        return std::format("argument {}: ignored explicit argument {}",
                           display_name(spec), py_repr(*explicit_value));
      }
      set_flag(spec);
      return std::nullopt;
    }
    std::string value;
    if (explicit_value) {
      value = std::move(*explicit_value);
    } else if (index_ < args_.size() &&
               (word || !looks_like_option(args_[index_]))) {
      value = args_[index_++];
    } else {
      return std::format("argument {}: expected one argument",
                         display_name(spec));
    }
    if (spec.name == "jobs") {
      std::optional<int> jobs = python_int(value);
      if (!jobs) {
        return std::format("argument {}: invalid int value: {}",
                           display_name(spec), py_repr(value));
      }
      value = std::to_string(*jobs);
    }
    if (spec.name != "only") options_.clear_values(spec.name);
    options_.add_value(spec.name, std::move(value));
    return std::nullopt;
  }

  void set_flag(const OptionSpec& spec) { options_.set(spec.name); }

  std::span<const std::string> args_;
  std::size_t index_ = 0;
  Options options_;
  std::vector<std::string> unknown_;
};

bool needs_quotes(std::string_view arg) {
  if (arg.empty()) return true;
  return std::ranges::any_of(arg, [](char c) {
    const bool safe = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') ||
                      std::string_view("@%+=:,./-_").contains(c);
    return !safe;
  });
}

}  // namespace

std::span<const OptionSpec> option_table() { return kOptions; }

const OptionSpec* find_option(std::string_view name) {
  for (const OptionSpec& spec : kOptions) {
    if (spec.name == name || (!spec.alias.empty() && spec.alias == name)) {
      return &spec;
    }
  }
  return nullptr;
}

std::string display_name(const OptionSpec& spec) {
  std::string name;
  if (spec.letter != '\0') name = std::format("-{}/", spec.letter);
  name += std::format("--{}", spec.name);
  if (!spec.alias.empty()) name += std::format("/--{}", spec.alias);
  return name;
}

bool Options::has(std::string_view name) const { return flags_.contains(name); }

void Options::set(std::string_view name, bool on) {
  if (on) {
    flags_.emplace(name);
  } else if (auto found = flags_.find(name); found != flags_.end()) {
    flags_.erase(found);
  }
}

std::optional<std::string> Options::value(std::string_view name) const {
  auto found = values_.find(name);
  if (found == values_.end() || found->second.empty()) return std::nullopt;
  return found->second.back();
}

std::vector<std::string> Options::values(std::string_view name) const {
  auto found = values_.find(name);
  return found == values_.end() ? std::vector<std::string>{} : found->second;
}

void Options::add_value(std::string_view name, std::string value) {
  auto found = values_.find(name);
  if (found == values_.end()) {
    found =
        values_.emplace(std::string(name), std::vector<std::string>{}).first;
  }
  found->second.push_back(std::move(value));
}

void Options::clear_values(std::string_view name) {
  if (auto found = values_.find(name); found != values_.end()) {
    values_.erase(found);
  }
}

std::expected<Options, std::string> parse_args(
    std::span<const std::string> args) {
  return Parser(args).run();
}

std::vector<std::string> compose_args(const Options& options,
                                      Spelling spelling) {
  const std::string_view dashes = spelling == Spelling::kDashes ? "--" : "";
  std::vector<std::string> args;
  for (const OptionSpec& spec : kOptions) {
    if (spec.stage == kHidden) continue;
    const std::string name = std::format("{}{}", dashes, spec.name);
    if (!spec.takes_value) {
      if (options.has(spec.name)) args.push_back(name);
      continue;
    }
    for (const std::string& value : options.values(spec.name)) {
      // A value that starts with a dash, or none, stays with its name.
      if (value.empty() || value.starts_with('-')) {
        args.push_back(std::format("{}={}", name, value));
      } else {
        args.push_back(name);
        args.push_back(value);
      }
    }
  }
  return args;
}

std::optional<std::string> check(Options& options, bool on_pc) {
  auto on = [&options](std::string_view name) { return options.has(name); };
  if (on("preview")) options.set("termux");
  const bool outputs = on("ast") || on("ir") || on("asm");
  // The cloud's APK is always the maximum optimization's (android-ci-max);
  // Termux's comes in each of its four builds.
  if (on("cloud") && (on("preview") || on("clean") || on("check-only"))) {
    return "--cloud builds on GitHub: not with --preview, --clean or "
           "--check-only";
  }
  if (on("termux") &&
      (on("no-install") || options.value("port") || on("verbose"))) {
    return "--no-install, --port and --verbose are for the APK, not --termux "
           "(no Gradle there)";
  }
  if (on("cloud") && (outputs || on("doc") || on("check"))) {
    return "--check, --ast, --ir, --asm and --doc need a build here, not "
           "--cloud (its own qmllint and clang-tidy run there)";
  }
  if (!options.values("only").empty() && !(on("check-only") || outputs)) {
    return "--only narrows the outputs (--ast, --ir, --asm), and with "
           "--check-only the checks: alone it would do nothing";
  }
  if (on("check-only") && on("clean")) {
    return "--check-only checks the build dir as it is: not --clean";
  }
  if (on("check-only") && on("no-check") && !(outputs || on("doc"))) {
    return "--check-only --no-check without --ast, --ir, --asm or --doc has "
           "nothing to do";
  }
  if (auto jobs = options.value("jobs"); jobs && std::stoi(*jobs) < 1) {
    return "--jobs takes 1 or more";
  }
  if (on("all") && (on("preview") || on("check-only") || on("log") ||
                    on("debuggable") || on("rel-with-deb-info"))) {
    return "--all makes every build (the APKs, or with --termux Termux's "
           "four), opening none: not with --preview, --check-only or --log, "
           "nor --debuggable or --rel-with-deb-info (they are in it)";
  }
  if (on("opt-off") && (!on("all") || on("cloud") || on("max-optimization"))) {
    return "--opt-off takes --all's app off -x's optimization: only with "
           "--all, and not with --cloud (the cloud's is always at -x's) nor "
           "--max-optimization";
  }
  if (on("debuggable") && (on("preview") || on("max-optimization"))) {
    return "--debuggable is a Debug build: not with --preview or "
           "--max-optimization";
  }
  if (on("rel-with-deb-info") &&
      (on("preview") || on("max-optimization") || on("debuggable"))) {
    return "--rel-with-deb-info is a RelWithDebInfo build: not with "
           "--preview, --max-optimization or --debuggable";
  }
  if (on("browsers-on") && (on("no-boost") || on("cloud"))) {
    return "--browsers-on keeps the browsers out of the boost: not with "
           "--no-boost or --cloud, which boost nothing";
  }
  if (on("free-memory") && on("cloud")) {
    return "--free-memory makes room for a build here: not with --cloud";
  }
  if (on_pc && (on("termux") || on("unfreeze") || on("browsers-on") ||
                on("free-memory"))) {
    return "on the PC (no Termux here) it builds the APK with the presets "
           "pc-*: --termux, --preview, --unfreeze, --browsers-on and "
           "--free-memory are the phone's";
  }
  if (on("background") && on("log")) {
    return "--background gives the terminal back: nothing would follow --log "
           "there";
  }
  return std::nullopt;
}

std::vector<const OptionSpec*> unported(const Options& options) {
  std::vector<const OptionSpec*> found;
  for (const OptionSpec& spec : kOptions) {
    if (spec.stage == kOne || spec.stage == kHidden) continue;
    const bool asked = spec.takes_value ? !options.values(spec.name).empty()
                                        : options.has(spec.name);
    if (asked) found.push_back(&spec);
  }
  return found;
}

std::string unported_message(const OptionSpec& spec) {
  if (spec.stage == kNotHere) {
    return std::format("{} compiles buildApk.py itself: run ./buildApk.py --{}",
                       display_name(spec), spec.name);
  }
  return std::format(
      "{} comes with stage {} of the port from buildapk/ (see "
      "docs/superpowers/specs/2026-11-17-maestro-design.md); "
      "./buildApk.py runs it meanwhile",
      display_name(spec), std::to_underlying(spec.stage));
}

std::string shell_join(std::span<const std::string> args) {
  std::string line;
  for (const std::string& arg : args) {
    if (!line.empty()) line += ' ';
    if (!needs_quotes(arg)) {
      line += arg;
      continue;
    }
    line += '\'';
    for (char c : arg) {
      if (c == '\'') {
        line += "'\\''";
      } else {
        line += c;
      }
    }
    line += '\'';
  }
  return line;
}

std::string usage_text() {
  return R"(examples (words as CMake takes them, or buildApk.py's letters):
  maestro                       the menu: arrow keys, Enter or a touch
  maestro build                 build, sign, install, open the APK
  maestro change proj -C DIR    build DIR's project from now on, from any
                                folder (a name alone: the folder beside
                                the current project); alone, shows it
  maestro max                   the same with ThinLTO and -O3 (build-max/)
  maestro -x                    the same, by its letter
  maestro -b max log            -x, no boost, then follow the app's log
  maestro debuggable            the debuggable APK (…debug, debug key,
                                C++ in Debug, build-debug/), beside the app
  maestro rel-with-deb-info     the same APK, its C++ in RelWithDebInfo
  maestro all                   the three side by side (the app at -x's,
                                -D's and -X's), none opened; all opt-off:
                                the app at its plain preset
  maestro max no-install        build and sign only
  maestro max jobs 2            two jobs at once (-xj2)
  maestro termux log            for Termux:X11, then follow its log
  maestro preview               live QML preview on Termux:X11
  maestro tail                  follow the newest run's log (Ctrl+C)
  maestro stop                  stop the newest run
  maestro max background        start it, give the terminal back

letters (combine the ones without a value; one with a value goes last, as
-xj2, or alone, as -P 5555), and their words (a unique start will do):
  -t termux   -x max-optimization  -c clean      -n no-install  -r no-run
  -l log      -b no-boost          -u unfreeze   -f force       -p preview
  -g cloud    -P PORT              -C check      -N no-check    -a ast
  -i ir       -s asm               -d doc        -j JOBS        -o TEXT
  -k check-only                    -v verbose    -e usage       -T tail
  -K stop     -B background        -L FILE       -D debuggable  -h help
  -w browsers-on                   -X rel-with-deb-info
  -M free-memory                   -A all        -O opt-off

not here yet (./buildApk.py runs them meanwhile): the checks and their
outputs, the cloud and Gradle's verbose (-C -N -a -i -s -d -o -k -g -v, stage
2), the boost and the phone's state (-u -w -M, stage 3: until then no build
here boosts the phone). -E and -W compile buildApk.py itself.
logs: every run, whole, in logs/buildApk-<preset>-<date>.log (the newest
20), shared with ./buildApk.py, whose -T and -K see this program's runs.
)";
}

std::string help_text() {
  std::string text =
      "usage: maestro [word | -letters | --option] ...\n\n"
      "Build the APK from the sources and update it on the phone, or with\n"
      "termux build the app for Termux:X11. Alone, it shows a menu.\n\n"
      "options:\n";
  for (const OptionSpec& spec : kOptions) {
    if (spec.stage == kHidden) continue;
    std::string names = display_name(spec);
    if (spec.takes_value) names += " " + std::string(spec.metavar);
    std::string label(spec.label);
    if (spec.stage != kOne) {
      label += spec.stage == kNotHere ? " (./buildApk.py only)"
                                      : " (not yet: ./buildApk.py)";
    }
    text += std::format("  {:<32} {}\n", names, label);
  }
  text += "\nmaestro usage shows examples and every letter.\n";
  return text;
}

}  // namespace maestro
