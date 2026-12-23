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
// The Doxygen HTML's host (Doxy).
constexpr std::string_view kDoxy = "doxy";
constexpr std::string_view kZips = "zips";
constexpr std::string_view kLibsWord = "libs";
constexpr std::string_view kShadersWord = "shaders";
constexpr std::string_view kSoundsWord = "sounds";
constexpr std::string_view kDoxyUsage = "doxy [open | close]";

// doxy's words: its action, and whether a folder follows it (host's).
struct DoxyWord {
  std::string_view name;
  DoxyAction action;
  bool takes_folder;
};
constexpr auto kDoxyWords = std::to_array<DoxyWord>({
    {.name = "open", .action = DoxyAction::kOpen, .takes_folder = false},
    {.name = "close", .action = DoxyAction::kClose, .takes_folder = false},
    {.name = "host", .action = DoxyAction::kHost, .takes_folder = true},
});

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
    {"window", Word::kWindow},
    {"stop", Word::kStop},
    {"unfreeze", Word::kUnfreeze},
    {"mcp", Word::kMcp},
    {"clock", Word::kClock},
});

std::optional<Word> word_of(std::string_view arg) {
  for (const NamedWord& named : kWords) {
    if (named.name == arg) return named.word;
  }
  return std::nullopt;
}

// A word's topic, read as a word of its own: help adb is Word::kHelpAdb
// (the user, 2026-12-07: "registra isso no maestro help adb"). A topic more
// is a row here, its Word and its page (options.h).
struct WordTopic {
  Word word;
  std::string_view topic;
  Word becomes;
};
constexpr auto kTopics = std::to_array<WordTopic>({
    {Word::kHelp, "adb", Word::kHelpAdb},
});

// The topics a word takes, as `a|b` (empty when none), for its error.
std::string topics_of(Word word) {
  std::string topics;
  for (const WordTopic& row : kTopics) {
    if (row.word != word) continue;
    if (!topics.empty()) topics += '|';
    topics += row.topic;
  }
  return topics;
}

constexpr std::string_view kChangeUsage =
    "change proj -C <folder> (a path, or the name of a folder beside the "
    "current project); alone, it shows the project";
constexpr std::string_view kTestUsage =
    "test [project current] [-g|cloud] (GitHub's Tests run of this branch, "
    "the default) or test [project current] -l|local [-R REGEX] (here, "
    "natively; -R only the tests it names)";
constexpr std::string_view kRepeatUsage =
    "again [-C|current] (this project's last build) or again [-L|last] "
    "(the last build anywhere)";

// What the words of `maestro test` build: the command, and whether -g
// asked for the cloud (the default, but refused beside -l or -R).
struct TestDraft {
  RunTests command;
  bool cloud = false;
};

// A word of `maestro test` (CLAUDE.md's rule 11): its name, what its value
// is (empty when it takes none) and what it sets.
struct TestWord {
  std::string_view name;
  std::string_view needs;
  std::optional<std::string> (*apply)(TestDraft& draft, std::string_view value);
};

std::optional<std::string> test_on_cloud(TestDraft& draft, std::string_view) {
  draft.cloud = true;
  return std::nullopt;
}

std::optional<std::string> test_here(TestDraft& draft, std::string_view) {
  draft.command.where = TestWhere::kLocal;
  return std::nullopt;
}

std::optional<std::string> test_only(TestDraft& draft, std::string_view regex) {
  draft.command.only = std::string(regex);
  return std::nullopt;
}

// `maestro test project current` (the user, 2026-12-06: "pra testar o
// owlview maestro test project current"): the remembered project, the one
// `maestro test` always tests; `maestro self test` is maestro's own.
std::optional<std::string> test_project(TestDraft&, std::string_view name) {
  if (name == "current") return std::nullopt;
  return std::format(
      "test: project {}: only current, the remembered project (maestro "
      "change proj -C <folder> picks another)",
      name);
}

constexpr auto kTestWords = std::to_array<TestWord>({
    {"-g", "", test_on_cloud},
    {"cloud", "", test_on_cloud},
    {"--cloud", "", test_on_cloud},
    {"-l", "", test_here},
    {"local", "", test_here},
    {"--local", "", test_here},
    {"-R", "a regex", test_only},
    {"--tests-regex", "a regex", test_only},
    {"project", "current", test_project},
});

// A word written with its value glued on (-Rplaylist,
// --tests-regex=playlist): the prefix and the word it stands for.
struct GluedTestWord {
  std::string_view prefix;
  std::string_view name;
};
constexpr auto kGluedTestWords = std::to_array<GluedTestWord>({
    {"--tests-regex=", "--tests-regex"},
    {"-R", "-R"},
});

// A test word's name and its glued value (empty when none).
std::pair<std::string_view, std::string_view> test_word_parts(
    std::string_view word) {
  const auto glued =
      std::ranges::find_if(kGluedTestWords, [word](const GluedTestWord& row) {
        return word.size() > row.prefix.size() && word.starts_with(row.prefix);
      });
  if (glued == kGluedTestWords.end()) return {word, {}};
  return {glued->name, word.substr(glued->prefix.size())};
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
      if (auto error = read(word)) return std::unexpected(*error);
    }
    return commands_;
  }

 private:
  // A command word and the member that reads what follows it (CLAUDE.md's
  // rule 11; the user, 2026-12-07: "variant com ponteiro de função ou lambda
  // e array constexpr, não std::function que ocupa heap"): a pointer to
  // member is two words in the table, nothing on the heap.
  struct CommandWord {
    std::string_view name;
    std::optional<std::string> (LineParser::*read)();
  };

  static std::span<const CommandWord> command_words() {
    // In a member function the class is complete, so the table can point
    // to members declared further down.
    static constexpr auto kCommandWords = std::to_array<CommandWord>({
        {kChange, &LineParser::change},
        {kRepeat, &LineParser::repeat},
        {kBuild, &LineParser::build_word},
        {kBuildShort, &LineParser::build_word},
        {kTest, &LineParser::test},
        {kStep, &LineParser::step},
        {kPair, &LineParser::pair},
        {kSelf, &LineParser::self},
        {kDoxy, &LineParser::doxy},
        {kZips, &LineParser::zips},
        {kLibsWord, &LineParser::libs},
        {kShadersWord, &LineParser::sources<Shaders, kShadersWord>},
        {kSoundsWord, &LineParser::sources<Sounds, kSoundsWord>},
    });
    return kCommandWords;
  }

  // Whether arg starts a command: one of the table's, or a word that takes
  // nothing (kWords).
  static bool is_command(std::string_view arg) {
    return std::ranges::contains(command_words(), arg, &CommandWord::name) ||
           word_of(arg).has_value();
  }

  // The command word, read with what follows it; the error, or nullopt.
  std::optional<std::string> read(std::string_view word) {
    const std::span<const CommandWord> words = command_words();
    const auto found = std::ranges::find(words, word, &CommandWord::name);
    if (found != words.end()) return (this->*found->read)();
    if (auto simple = word_of(word)) return plain(word, *simple);
    return std::format(
        "{}: after another command, a build starts with its word "
        "(build {} or B {})",
        word, word, word);
  }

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

  std::optional<std::string> doxy() {
    Doxy command;
    if (more() && !is_command(next())) {
      const auto found = std::ranges::find(kDoxyWords, next(), &DoxyWord::name);
      if (found == kDoxyWords.end()) {
        return std::format("{} is not doxy's: maestro {}", next(), kDoxyUsage);
      }
      ++index_;
      command.action = found->action;
      if (found->takes_folder) {
        if (!more()) return std::format("doxy {}: which folder?", found->name);
        command.html = args_[index_++];
      }
    }
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  std::optional<std::string> test() {
    TestDraft draft;
    while (more() && !is_command(next())) {
      const std::string& word = args_[index_++];
      auto [name, value] = test_word_parts(word);
      const auto found = std::ranges::find(kTestWords, name, &TestWord::name);
      if (found == kTestWords.end()) {
        return std::format("{} is not test's: maestro {}", word, kTestUsage);
      }
      if (!found->needs.empty() && value.empty()) {
        if (!more()) {
          return std::format("{} needs {}: maestro {}", name, found->needs,
                             kTestUsage);
        }
        value = args_[index_++];
      }
      if (auto error = found->apply(draft, value)) return error;
    }
    RunTests& command = draft.command;
    const bool cloud = draft.cloud;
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

  // A word that takes nothing but its topic (help adb, kTopics): what
  // follows it is another command.
  std::optional<std::string> plain(std::string_view name, Word word) {
    if (more()) {
      const auto topic =
          std::ranges::find_if(kTopics, [&](const WordTopic& row) {
            return row.word == word && row.topic == next();
          });
      if (topic != kTopics.end()) {
        word = topic->becomes;
        ++index_;
      }
    }
    if (more() && !is_command(next())) {
      const std::string topics = topics_of(word);
      if (!topics.empty()) {
        return std::format("{} is not a topic of {}: maestro {} [{}]", next(),
                           name, name, topics);
      }
      return std::format(
          "{} takes nothing: maestro {} (then another command, "
          "as B {})",
          name, name, next());
    }
    commands_.emplace_back(Simple{word});
    return std::nullopt;
  }

  // build or B: the build's options up to the next command (never an
  // error: the build's own rules check them later).
  std::optional<std::string> build_word() {
    build();
    return std::nullopt;
  }

  // zips [letters]: the build's letters, read as a build's are.
  std::optional<std::string> zips() {
    Zips command;
    while (more() && !is_command(next())) {
      const std::string& arg = args_[index_++];
      command.args.push_back(arg);
      if (waits_for_value(arg) && more()) {
        command.args.push_back(args_[index_++]);
      }
    }
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  // libs [name...] [--log FILE]: the libraries' folders, by name.
  std::optional<std::string> libs() {
    Libs command;
    while (more() && !is_command(next())) {
      if (next() == "--log" && index_ + 1 < args_.size()) {
        ++index_;
        command.log = args_[index_++];
        continue;
      }
      if (next().starts_with('-')) {
        return std::format("{} is not libs': maestro libs [name...]", next());
      }
      command.names.push_back(args_[index_++]);
    }
    commands_.emplace_back(std::move(command));
    return std::nullopt;
  }

  // shaders and sounds [-c] [path...]: folders and files, by their paths.
  template <typename Sources, const std::string_view& kWord>
  std::optional<std::string> sources() {
    Sources command;
    // The word again is a folder of that name: nobody asks for it twice.
    while (more() && (next() == kWord || !is_command(next()))) {
      const std::string& arg = args_[index_++];
      if (arg == "-c" || arg == "--clean") {
        command.again = true;
        continue;
      }
      if (arg.starts_with('-')) {
        return std::format("{0} is not {1}': maestro {1} [-c] [path...]", arg,
                           kWord);
      }
      command.paths.push_back(arg);
    }
    commands_.emplace_back(std::move(command));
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
