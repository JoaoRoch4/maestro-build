// SPDX-License-Identifier: BSD-3-Clause

#include "commands.h"

#include <PCH.h>

#include "options.h"

namespace maestro {

namespace {

constexpr std::string_view kChange = "change";
constexpr std::string_view kRepeat = "again";
// B is build (the user: "B e build é a mesma coisa").
constexpr std::string_view kBuild = "build";
constexpr std::string_view kBuildShort = "B";
// test is also the build's word for -T (a start of test-after): `maestro B
// -x test` reads as a build, then the tests, which is what -T does.
constexpr std::string_view kTest = "test";
// A single step, for the run's worker: everything after it is the step's.
constexpr std::string_view kStep = "step";
// adb paired with the phone once (`maestro pair <code> [port]`): the step
// pair, so everything after it is its own too.
constexpr std::string_view kPair = "pair";
// maestro rebuilt from its own sources, then the new binary opened with the
// words after it (`maestro self B -x`): the step self, so they are its own.
constexpr std::string_view kSelf = "self";

struct NamedWord {
  std::string_view name;
  Word word;
};
constexpr auto kWords = std::to_array<NamedWord>({
    {"help", Word::kHelp},
    {"-h", Word::kHelp},
    {"--help", Word::kHelp},
    {"usage", Word::kUsage},
    {"tail", Word::kTail},
    {"stop", Word::kStop},
    {"unfreeze", Word::kUnfreeze},
    {"mcp", Word::kMcp},
});

std::optional<Word> word_of(std::string_view arg) {
  for (const NamedWord& named : kWords) {
    if (named.name == arg) return named.word;
  }
  return std::nullopt;
}

constexpr std::string_view kChangeUsage =
    "change proj -C <folder> (a path, or the name of a folder beside the "
    "current project); alone, it shows the project";
constexpr std::string_view kTestUsage =
    "test [-g|cloud] (GitHub's Tests run of this branch, the default) or "
    "test -l|local [-R REGEX] (here, natively; -R only the tests it names)";
constexpr std::string_view kRepeatUsage =
    "again [-C|current] (this project's last build) or again [-L|last] "
    "(the last build anywhere)";

bool is_command(std::string_view arg) {
  return arg == kChange || arg == kRepeat || arg == kBuild ||
         arg == kBuildShort || arg == kTest || arg == kStep || arg == kPair ||
         arg == kSelf || word_of(arg).has_value();
}

// Whether arg leaves its option waiting for a value in the next argument:
// -j, -xj, --jobs, jobs (the build's own words), but not -j2 or --jobs=2.
bool waits_for_value(std::string_view arg) {
  if (arg.starts_with("--")) {
    if (arg.contains('=')) return false;
    const OptionSpec* spec = find_option(arg.substr(2));
    return spec != nullptr && spec->takes_value;
  }
  if (arg.starts_with('-') && arg.size() > 1) {
    // Letters combine; one with a value takes the rest, so only the last
    // letter can wait.
    for (std::size_t i = 1; i < arg.size(); ++i) {
      for (const OptionSpec& spec : option_table()) {
        if (spec.letter != arg[i]) continue;
        if (spec.takes_value) return i + 1 == arg.size();
      }
    }
    return false;
  }
  if (arg.contains('=')) return false;
  const OptionSpec* spec = find_option(arg);
  return spec != nullptr && spec->takes_value;
}

class LineParser {
 public:
  explicit LineParser(std::span<const std::string> args) : args_(args) {}

  std::expected<std::vector<Command>, std::string> run() {
    // The build's options first need no word ("maestro max log"); after
    // another command, each starts with its own.
    if (more() && !is_command(next())) build();
    while (more()) {
      const std::string& word = args_[index_++];
      std::optional<std::string> error;
      if (word == kChange) {
        error = change();
      } else if (word == kRepeat) {
        error = repeat();
      } else if (word == kBuild || word == kBuildShort) {
        build();
      } else if (word == kTest) {
        error = test();
      } else if (word == kStep) {
        error = step();
      } else if (word == kPair) {
        error = pair();
      } else if (word == kSelf) {
        error = self();
      } else if (auto simple = word_of(word)) {
        error = plain(word, *simple);
      } else {
        error = std::format(
            "{}: after another command, a build starts with its word "
            "(build {} or B {})",
            word, word, word);
      }
      if (error) return std::unexpected(*error);
    }
    return commands_;
  }

 private:
  bool more() const { return index_ < args_.size(); }
  const std::string& next() const { return args_[index_]; }

  std::optional<std::string> change() {
    if (!more() || (next() != "proj" && next() != "project")) {
      return std::format("change what? maestro {}", kChangeUsage);
    }
    ++index_;
    ChangeProject command;
    if (more() && (next() == "-C" || next() == "--directory")) {
      ++index_;
      if (!more()) return std::format("no folder: maestro {}", kChangeUsage);
      command.folder = args_[index_++];
    } else if (more() && next().starts_with("-C") && next().size() > 2) {
      command.folder = args_[index_++].substr(2);
    } else if (more() && next().starts_with("--directory=")) {
      constexpr auto kPrefix = std::string_view("--directory=").size();
      command.folder = args_[index_++].substr(kPrefix);
    } else if (more() && !next().starts_with('-') && !is_command(next())) {
      command.folder = args_[index_++];
    } else if (more() && !is_command(next())) {
      return std::format("{} is not change proj's: maestro {}", next(),
                         kChangeUsage);
    }
    commands_.emplace_back(command);
    return std::nullopt;
  }

  std::optional<std::string> repeat() {
    RepeatBuild command;
    if (more() && !is_command(next())) {
      const std::string& word = next();
      if (word == "-C" || word == "current" || word == "--current") {
        ++index_;
      } else if (word == "-L" || word == "last" || word == "--last") {
        command.which = Repeat::kLast;
        ++index_;
      } else {
        return std::format("{} is not again's: maestro {}", word, kRepeatUsage);
      }
    }
    commands_.emplace_back(command);
    return std::nullopt;
  }

  std::optional<std::string> step() {
    if (!more()) return "step: which one? maestro step <name> <args…>";
    StepRun command{.name = args_[index_++], .args = {}};
    command.args.assign(args_.begin() + static_cast<std::ptrdiff_t>(index_),
                        args_.end());
    index_ = args_.size();
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  std::optional<std::string> pair() {
    StepRun command{.name = std::string(kPair), .args = {}};
    command.args.assign(args_.begin() + static_cast<std::ptrdiff_t>(index_),
                        args_.end());
    index_ = args_.size();
    if (command.args.empty() || command.args.size() > 2) {
      return "pair: maestro pair <code> [port] (Developer options > Wireless "
             "debugging > Pair device with pairing code)";
    }
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  std::optional<std::string> self() {
    StepRun command{.name = std::string(kSelf), .args = {}};
    command.args.assign(args_.begin() + static_cast<std::ptrdiff_t>(index_),
                        args_.end());
    index_ = args_.size();
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  std::optional<std::string> test() {
    RunTests command;
    bool cloud = false;
    while (more() && !is_command(next())) {
      const std::string& word = args_[index_++];
      if (word == "-g" || word == "cloud" || word == "--cloud") {
        cloud = true;
      } else if (word == "-l" || word == "local" || word == "--local") {
        command.where = TestWhere::kLocal;
      } else if (word == "-R" || word == "--tests-regex") {
        if (!more()) {
          return std::format("-R needs a regex: maestro {}", kTestUsage);
        }
        command.only = args_[index_++];
      } else if (word.starts_with("-R") && word.size() > 2) {
        command.only = word.substr(2);
      } else if (word.starts_with("--tests-regex=")) {
        command.only = word.substr(std::string_view("--tests-regex=").size());
      } else {
        return std::format("{} is not test's: maestro {}", word, kTestUsage);
      }
    }
    if (cloud && command.where == TestWhere::kLocal) {
      return std::format("test: -g (cloud) or -l (local), not both: maestro {}",
                         kTestUsage);
    }
    // -R picks tests here: alone, it means -l.
    if (command.only) {
      if (cloud) {
        return std::format(
            "test: -R runs some tests here, the cloud runs them all: maestro "
            "{}",
            kTestUsage);
      }
      command.where = TestWhere::kLocal;
    }
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  // A word that takes nothing: what follows it is another command.
  std::optional<std::string> plain(std::string_view name, Word word) {
    if (more() && !is_command(next())) {
      return std::format(
          "{} takes nothing: maestro {} (then another command, "
          "as B {})",
          name, name, next());
    }
    commands_.emplace_back(Simple{word});
    return std::nullopt;
  }

  void build() {
    Build command;
    while (more() && !is_command(next())) {
      const std::string& arg = args_[index_++];
      command.args.push_back(arg);
      if (waits_for_value(arg) && more()) {
        command.args.push_back(args_[index_++]);
      }
    }
    commands_.emplace_back(std::move(command));
  }

  std::span<const std::string> args_;
  std::size_t index_ = 0;
  std::vector<Command> commands_;
};

}  // namespace

std::expected<std::vector<Command>, std::string> parse_line(
    std::span<const std::string> args) {
  return LineParser(args).run();
}

}  // namespace maestro
