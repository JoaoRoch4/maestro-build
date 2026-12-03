// SPDX-License-Identifier: BSD-3-Clause

#include "menu_model.h"

#include <format>
#include <string_view>
#include <utility>

namespace maestro {

namespace {

// Not entries: the buttons' (help, usage, tail, stop).
bool is_button(std::string_view name) {
  return name == "help" || name == "usage" || name == "tail" || name == "stop";
}

std::string trimmed(std::string_view text) {
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  return std::string(text);
}

}  // namespace

std::string MenuEntry::label() const {
  std::string label = spec->letter == '\0'
                          ? std::string(spec->name)
                          : std::format("-{} {}", spec->letter, spec->name);
  if (!enabled) {
    label += std::format(" (stage {})", std::to_underlying(spec->stage));
  }
  return label;
}

MenuModel::MenuModel(const Options& start, bool on_pc) : on_pc_(on_pc) {
  for (const OptionSpec& spec : option_table()) {
    if (spec.stage == Stage::kHidden || spec.stage == Stage::kNotHere ||
        is_button(spec.name)) {
      continue;
    }
    MenuEntry entry;
    entry.spec = &spec;
    entry.enabled = spec.stage == Stage::kOne;
    if (spec.takes_value) {
      // A repeated option (-o) shows its last value; the menu sets one.
      entry.value = start.value(spec.name).value_or("");
    } else {
      entry.checked = start.has(spec.name);
    }
    entries_.push_back(std::move(entry));
  }
}

bool MenuModel::toggle(std::size_t index) {
  MenuEntry& entry = entries_.at(index);
  if (!entry.enabled && !entry.checked) return false;
  entry.checked = !entry.checked;
  return true;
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
  if (auto missing = unported(*parsed); !missing.empty()) {
    return unported_message(*missing.front());
  }
  return std::nullopt;
}

std::optional<std::vector<std::string>> MenuModel::args_for(
    MenuAction action) const {
  switch (action) {
    case MenuAction::kBuild:
      return args();
    case MenuAction::kTail:
      return std::vector<std::string>{"tail"};
    case MenuAction::kStop:
      return std::vector<std::string>{"stop"};
    case MenuAction::kUsage:
      return std::vector<std::string>{"usage"};
    case MenuAction::kQuit:
      return std::nullopt;
  }
  return std::nullopt;
}

}  // namespace maestro
