// SPDX-License-Identifier: BSD-3-Clause

#include "options.h"

#include <PCH.h>

#include "target.h"

namespace maestro {

namespace {

using enum Stage;

// The build's options (the user, 2026-12-01: "toda a estrutura de args do
// buildApk.py vai ser refeita"): maestro's own, no longer cli.py's, though
// they keep its names; help, usage, tail, stop and unfreeze are words now
// (commands.h), and -T is the tests after the build. Until its stage is
// ported, py/'s steps ran each; all are C++ since 2026-12-05: maestro never
// runs
// ./buildApk.py. The labels are the menu's: one short line.
constexpr auto kOptions = std::to_array<OptionSpec>({
    {'t', "termux", "", false, "", "build for Termux:X11 instead of the APK",
     kOne},
    // "max" is a name of its own, not a prefix: since --maxxxl, "max" would
    // start two names, and `maestro max` and the menu's saved "max" were
    // refused as ambiguous (2026-12-12, the user: -z is "todas as flags de
    // otimização máxima do clang e lld … o máximo de velocidade possível",
    // a build of its own beside -x).
    {'x', "max-optimization", "max", false, "",
     "ThinLTO and -O3 (build/build-max/)", kOne},
    // OwlView's *-maxxxl presets (the user, 2026-12-11: "deixa -O3 sem
    // conservação de tamanho só velocidade"), here, on Termux:X11 or in the
    // cloud.
    {'z', "maxxxl", "", false, "",
     "speed only: -O3 everywhere (build/build-maxxxl/)", kOne},
    {'c', "clean", "", false, "", "delete the build dir first", kOne},
    {'n', "no-install", "", false, "", "stop after signing the APK", kOne},
    {'r', "no-run", "", false, "", "don't open the app after installing", kOne},
    {'l', "log", "", false, "", "follow the app's log after opening it", kOne},
    {'b', "no-boost", "", false, "", "no boost while building", kOne},
    {'w', "browsers-on", "", false, "", "the browsers and YouTube left running",
     kThree},
    {'M', "free-memory", "", false, "", "close the background apps first",
     kThree},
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
    {'B', "background", "no-tail", false, "", "give the terminal back at once",
     kOne},
    {'L', "log-file", "", true, "FILE", "the run's log there", kOne},
    {'D', "debuggable", "", false, "", "the debuggable APK (Debug)", kOne},
    {'X', "rel-with-deb-info", "", false, "",
     "the debuggable APK (RelWithDebInfo)", kOne},
    {'A', "all", "", false, "", "every version: the app, -D's and -X's", kOne},
    {'O', "opt-off", "", false, "", "with all: the app at its plain preset",
     kOne},
    {'T', "test-after", "", false, "", "the tests after it (maestro test)",
     kOwn},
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

Lookup look_up(std::string_view prefix) {
  Lookup found;
  for (const OptionSpec& spec : kOptions) {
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
    auto spec = resolve(name, "--");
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
    auto spec = resolve(name, "");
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
      std::string_view name, std::string_view dashes) {
    if (name.empty()) return nullptr;
    Lookup found = look_up(name);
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

Options for_next_build(Options options) {
  options.set("clean", false);
  return options;
}

namespace {

// --ast, --ir or --asm: the compiler's outputs, not an APK.
bool wants_outputs(const Options& options) {
  return options.has("ast") || options.has("ir") || options.has("asm");
}

// cli.py's rules as data (CLAUDE.md's rule 11, the user, 2026-12-06: "sem
// esse monte de if else usa std variant e constexpr array"): the first one
// whose breaks() holds refuses the options, with its why.
struct OptionRule {
  bool (*breaks)(const Options& options, bool on_pc);
  std::string_view why;
};
constexpr auto kOptionRules = std::to_array<OptionRule>({
    // The cloud's APK is always the maximum optimization's (android-ci-max).
    {[](const Options& o, bool) {
       return o.has("cloud") &&
              (o.has("preview") || o.has("clean") || o.has("check-only"));
     },
     "--cloud builds on GitHub: not with --preview, --clean or "
     "--check-only"},
    // The cloud build of Termux:X11 (OwlView's build-termux.yml, in
    // termux-docker) is gone (the user, 2026-12-06: "deleta tudo relacioado
    // a termux docker"): -t builds it here.
    {[](const Options& o, bool) { return o.has("termux") && o.has("cloud"); },
     "--termux --cloud: the cloud build of Termux:X11 went with "
     "termux-docker (2026-12-06); -t builds it here"},
    {[](const Options& o, bool) {
       return o.has("termux") &&
              (o.has("no-install") || o.value("port").has_value() ||
               o.has("verbose"));
     },
     "--no-install, --port and --verbose are for the APK, not --termux "
     "(no Gradle there)"},
    {[](const Options& o, bool) {
       return o.has("cloud") &&
              (wants_outputs(o) || o.has("doc") || o.has("check"));
     },
     "--check, --ast, --ir, --asm and --doc need a build here, not "
     "--cloud (its own qmllint and clang-tidy run there)"},
    {[](const Options& o, bool) {
       return !o.values("only").empty() &&
              !(o.has("check-only") || wants_outputs(o));
     },
     "--only narrows the outputs (--ast, --ir, --asm), and with "
     "--check-only the checks: alone it would do nothing"},
    {[](const Options& o, bool) {
       return o.has("check-only") && o.has("clean");
     },
     "--check-only checks the build dir as it is: not --clean"},
    {[](const Options& o, bool) {
       return o.has("check-only") && o.has("no-check") &&
              !(wants_outputs(o) || o.has("doc"));
     },
     "--check-only --no-check without --ast, --ir, --asm or --doc has "
     "nothing to do"},
    {[](const Options& o, bool) {
       const std::optional<std::string> jobs = o.value("jobs");
       return jobs && std::stoi(*jobs) < 1;
     },
     "--jobs takes 1 or more"},
    {[](const Options& o, bool) {
       return o.has("all") && (o.has("preview") || o.has("check-only") ||
                               o.has("log") || o.has("debuggable") ||
                               o.has("rel-with-deb-info") || o.has("maxxxl"));
     },
     "--all makes every build (the APKs, or with --termux Termux's "
     "four), opening none: not with --preview, --check-only or --log, "
     "nor --debuggable or --rel-with-deb-info (they are in it), nor "
     "--maxxxl (not one of them)"},
    {[](const Options& o, bool) {
       return o.has("opt-off") &&
              (!o.has("all") || o.has("cloud") || o.has("max-optimization") ||
               o.has("maxxxl"));
     },
     "--opt-off takes --all's app off -x's optimization: only with "
     "--all, and not with --cloud (the cloud's is always at -x's) nor "
     "--max-optimization"},
    // -x, -X and -D together are a queue of builds, one per letter
    // (targets_for()), not a refusal (the user, 2026-12-06: "xXD funcionar
    // com o maestro fazendo uma fila de builds em vez de recusar"); the
    // preview is Termux:X11's one quick build.
    {[](const Options& o, bool) {
       return o.has("preview") &&
              (o.has("debuggable") || o.has("rel-with-deb-info") ||
               o.has("maxxxl"));
     },
     "--preview is Termux:X11's quick build: not with --debuggable, "
     "--rel-with-deb-info or --maxxxl"},
    // On the PC an APK's preset is its pc-* twin, and OwlView has no
    // pc-android-maxxxl: -z is the phone's, or the cloud's (-gz).
    {[](const Options& o, bool on_pc) {
       return on_pc && o.has("maxxxl") && !o.has("cloud");
     },
     "--maxxxl builds OwlView's android-maxxxl or termux-maxxxl, which have "
     "no pc-* twin: on the PC only with --cloud (-gz)"},
    // A queue opens none (the same day: "em build em fila nao abre"), as
    // --all: nothing for --log to follow, and --check-only checks one.
    {[](const Options& o, bool) {
       return is_queue(o) && (o.has("log") || o.has("check-only"));
     },
     "-x, -z, -D and -X together are a queue that opens none: not with "
     "--log or --check-only"},
    {[](const Options& o, bool) {
       return o.has("browsers-on") && (o.has("no-boost") || o.has("cloud"));
     },
     "--browsers-on keeps the browsers out of the boost: not with "
     "--no-boost or --cloud, which boost nothing"},
    {[](const Options& o, bool) {
       return o.has("free-memory") && o.has("cloud");
     },
     "--free-memory makes room for a build here: not with --cloud"},
    {[](const Options& o, bool on_pc) {
       return on_pc &&
              (o.has("termux") || o.has("browsers-on") || o.has("free-memory"));
     },
     "on the PC (no Termux here) it builds the APK with the presets "
     "pc-*: --termux, --preview, --browsers-on and --free-memory are "
     "the phone's"},
    {[](const Options& o, bool) { return o.has("background") && o.has("log"); },
     "--background gives the terminal back: nothing would follow --log "
     "there"},
    {[](const Options& o, bool) {
       return o.has("test-after") &&
              (o.has("background") || o.has("check-only"));
     },
     "--test-after tests what the build made: not with --background "
     "(it hasn't ended) or --check-only (nothing built)"},
});

}  // namespace

std::optional<std::string> check(Options& options, bool on_pc) {
  // --preview is a --termux build.
  if (options.has("preview")) options.set("termux");
  const auto broken = std::ranges::find_if(
      kOptionRules,
      [&](const OptionRule& rule) { return rule.breaks(options, on_pc); });
  if (broken == kOptionRules.end()) return std::nullopt;
  return std::string(broken->why);
}

std::vector<std::string> worker_args(const Options& options) {
  Options passed = options;
  for (const OptionSpec& spec : kOptions) {
    if (spec.stage != kOwn) continue;
    passed.set(spec.name, false);
    passed.clear_values(spec.name);
  }
  return compose_args(passed, Spelling::kDashes);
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
  return R"(maestro: commands, several on one line, each with its own letters
  maestro                       the menu: arrow keys, Enter or a touch
  maestro [build|B] LETTERS     build, sign, install, open (no word at the
                                start is a build: maestro -x, maestro max)
  maestro test [-g|-l] [-R RE]  the tests: the cloud's Tests run of this
                                branch (-g, the default), or here, natively
                                (-l; -R only the ones RE names)
  maestro test project current  the same, said in full: the remembered
                                project's (maestro self test: maestro's)
  maestro bc [LETTERS]          buildcloud: GitHub Actions builds, the phone
                                signs and installs; first it checks GitHub
                                against here: -push-local commits, -push-cloud
                                commits and pushes, with --FORCE pushes over
                                it; with neither, a menu asks
  maestro again [-C|-L]         the last build again: here (-C) or anywhere,
                                in its project (-L)
  maestro change proj -C DIR    build DIR's project from now on, from any
                                folder (a name alone: beside the current one)
  maestro gh                    gh's version against its latest, GitHub's
                                branch against here, the branch's last runs
  maestro tail                  follow the newest run's log (Ctrl+C)
  maestro window                the running build's window again, as maestro
                                alone opens it
  maestro stop                  stop the newest run
  maestro unfreeze              only undo a dead run's boost
  maestro clock                 the system's hour against the internet's (the
                                hours a run's lines show are the internet's)
  maestro doxy [open]           serve the project's Doxygen HTML (the newest
                                build/*/doc/html, made by -d) on
                                127.0.0.1:8750 and open it in Firefox
  maestro doxy close            stop serving it
  maestro zips [letters]        only the APK's yt-dlp and gallery-dl zips, made
                                by make, in the build dir the letters pick
  maestro libs [NAME...]        compile the libraries beside the project
                                (owl-stl, Upper-Level-Vulkan) into their
                                libs/: these, or the outdated ones
  maestro shaders [-c] [PATH...]
                                compile the project's .glsl, .hlsl and .slang
                                (or these folders' and files) to SPIR-V, in
                                spv/ beside each: what changed, or all (-c)
  maestro sounds [-c] [PATH...]
                                compile the .mp3, .wav, .flac, .m4a and .ogg
                                of the project's sounds folders (or these) to
                                .opus beside each, the silence at the ends
                                cut: what changed, or all (-c); a build does
                                it first
  maestro self [WORDS]          rebuild maestro from its sources (logged in its
                                logs/self-<date>.log), install it and open the
                                new one, with WORDS (self B -x); the menu
                                with none, on a terminal
  maestro self test [WORDS]     the same, the tests' own build and ctest
                                first: nothing installed unless they pass
  maestro self proot-fedora [test]
                                from Termux, the proot's maestro (the fedora
                                preset, aarch64, glibc) built in its container
                                by proot-distro login and installed in its
                                ~/.local/bin; nothing opened
  maestro pair CODE [PORT]      pair Termux's adb with the phone, once (the
                                code of Wireless debugging > Pair device with
                                pairing code); then the port is found alone
  maestro mcp                   maestro's MCP server on stdio (for agents)
  maestro help | usage          the options | these examples
  maestro help adb              how maestro reaches the phone, pairing, and
                                adb by hand (never a second adb connect)

examples:
  maestro B -x -T               ThinLTO and -O3, then the tests
  maestro change proj -C X  B -x  again -L
  maestro bc -A -push-cloud     commit, push, the three APKs from the cloud

the build's letters (combine the ones without a value; one with a value goes
last, as -xj2, or alone, as -P 5555), and their words (a unique start will
do):
  -t termux   -x max-optimization  -c clean      -n no-install  -r no-run
  -l log      -b no-boost          -f force      -p preview     -g cloud (bc)
  -P PORT     -C check             -N no-check   -a ast         -i ir
  -s asm      -d doc               -j JOBS       -o TEXT        -k check-only
  -v verbose  -B background        -L FILE       -D debuggable  -A all
  -w browsers-on                   -X rel-with-deb-info         -O opt-off
  -M free-memory                   -T test-after

The run goes on in a process of its own (the worker, in native Termux),
writing logs/buildApk-<preset>-<date>.log, which this terminal follows:
Ctrl+C stops it (the boost undone), a second Ctrl+C or background leaves it
going (maestro tail follows it again, maestro stop stops it).
)";
}

std::string help_text() {
  std::string text =
      "usage: maestro [command [letters]] ...\n\n"
      "Build the APK from the sources and update it on the phone, or with\n"
      "termux build the app for Termux:X11. Alone, it shows a menu.\n\n"
      "commands: build (B), test, bc (buildcloud), again, change proj, gh,\n"
      "tail, window, stop, unfreeze, pair, self, mcp, help, usage\n\n"
      "the build's options:\n";
  for (const OptionSpec& spec : kOptions) {
    std::string names = display_name(spec);
    if (spec.takes_value) names += " " + std::string(spec.metavar);
    text += std::format("  {:<32} {}\n", names, spec.label);
  }
  text +=
      "\nmaestro usage shows the commands' letters and examples; maestro "
      "help adb,\nhow maestro reaches the phone and adb by hand.\n";
  return text;
}

std::string_view adb_help_text() {
  // The user, 2026-12-07: "registra isso no maestro help adb", after a
  // manual adb connect beside mDNS listed the phone twice.
  return R"(maestro help adb: how maestro reaches the phone, and adb by hand

maestro installs the APK and follows the app's log with adb (Termux's, on the
phone), always with -s and the phone's serial. It finds the phone in this
order: -P PORT,
the port remembered from the last run (adb: in the global maestro.yaml), the
phone's ports where adbd answers (not on the PC), native --adb, wireless
debugging announced over mDNS (asked of an adb server of its own, on port
5038), then the port typed at the prompt (only on a terminal). Without adb,
it installs with pm install through rish.

Pairing: only a paired key connects. With a key the phone doesn't know,
adb connect says just "failed to connect", even on the right port. Pair once
with maestro pair CODE [PORT] (Developer options > Wireless debugging > Pair
device with pairing code). Every adb that connects needs that key: pair each
one, or let them share one ~/.android/adbkey. Android drops a pairing unused
for 7 days, unless "Disable adb authorization timeout" is on. maestro never
turns wireless debugging on: that restarts adbd and drops Shizuku.

adb by hand: Termux's adb and the container's, when they are the same
version, share the adb server on port 5037, whichever started it. With
wireless debugging on, a server the container's adb started connects the
phone by itself over mDNS, as adb-<id>._adb-tls-connect._tcp. An
adb connect IP:PORT on top of it lists the phone twice, and every adb command
without -s then fails with "more than one device/emulator". Run adb devices
first; if the phone shows twice, drop the manual one:
adb disconnect IP:PORT.
)";
}

}  // namespace maestro
