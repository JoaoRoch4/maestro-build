// SPDX-License-Identifier: BSD-3-Clause

#include "menu_model.h"

#include <PCH.h>

namespace maestro {

namespace {

std::string trimmed(std::string_view text) {
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  return std::string(text);
}

}  // namespace

std::string MenuEntry::label() const {
  return spec->letter == '\0' ? std::string(spec->name)
                              : std::format("-{} {}", spec->letter, spec->name);
}

MenuModel::MenuModel(const Options& start, bool on_pc) : on_pc_(on_pc) {
  for (const OptionSpec& spec : option_table()) {
    // Unset here: apply() sets them from start.
    entries_.push_back(MenuEntry{.spec = &spec, .checked = false, .value = {}});
  }
  apply(start);
}

void MenuModel::apply(const Options& options) {
  for (MenuEntry& entry : entries_) {
    if (entry.spec->takes_value) {
      // A repeated option (-o) shows its last value; the menu sets one.
      entry.value = options.value(entry.spec->name).value_or("");
    } else {
      entry.checked = options.has(entry.spec->name);
    }
  }
}

void MenuModel::toggle(std::size_t index) {
  MenuEntry& entry = entries_.at(index);
  entry.checked = !entry.checked;
}

Options MenuModel::options() const {
  Options options;
  for (const MenuEntry& entry : entries_) {
    if (entry.spec->takes_value) {
      std::string value = trimmed(entry.value);
      if (!value.empty()) options.add_value(entry.spec->name, std::move(value));
    } else if (entry.checked) {
      options.set(entry.spec->name);
    }
  }
  return options;
}

std::vector<std::string> MenuModel::args() const {
  return compose_args(options());
}

std::string MenuModel::command_line() const {
  std::vector<std::string> line = {"maestro"};
  for (std::string& arg : args()) line.push_back(std::move(arg));
  return shell_join(line);
}

std::optional<std::string> MenuModel::problem() const {
  // Through the parser, as the run will read them: a value such as jobs
  // "x" fails there.
  auto parsed = parse_args(args());
  if (!parsed) return parsed.error();
  if (auto error = check(*parsed, on_pc_)) return error;
  return std::nullopt;
}

std::optional<std::vector<std::string>> MenuModel::args_for(
    MenuAction action) const {
  // The buttons that are a word of their own (the user, 2026-12-06: "sem
  // esse monte de if else usa std variant e constexpr array"); Build's are
  // the entries', Quit runs nothing.
  // Their words, blank between them.
  struct ActionWord {
    MenuAction action;
    std::string_view words;
  };
  static constexpr auto kActionWords = std::to_array<ActionWord>({
      {.action = MenuAction::kTail, .words = "tail"},
      {.action = MenuAction::kStop, .words = "stop"},
      {.action = MenuAction::kUsage, .words = "usage"},
      {.action = MenuAction::kAgain, .words = "again"},
      {.action = MenuAction::kSelf, .words = "self"},
      {.action = MenuAction::kSelfTest, .words = "self test"},
      {.action = MenuAction::kSelfProot, .words = "self proot-fedora"},
      {.action = MenuAction::kSelfProotTest, .words = "self proot-fedora test"},
      {.action = MenuAction::kWindow, .words = "window"},
  });
  if (action == MenuAction::kBuild) return args();
  const auto found =
      std::ranges::find(kActionWords, action, &ActionWord::action);
  if (found == kActionWords.end()) return std::nullopt;
  std::vector<std::string> words;
  for (const auto word : std::views::split(found->words, ' ')) {
    words.emplace_back(std::string_view(word));
  }
  return words;
}

}  // namespace maestro
