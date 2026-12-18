// SPDX-License-Identifier: BSD-3-Clause

#include "custombuild.h"

#include <PCH.h>

#include "shell.h"

namespace maestro {

namespace {

// The words of a line, split at the blanks.
std::vector<std::string> words_of(std::string_view line) {
  std::vector<std::string> words;
  for (auto word : std::views::split(line, ' ')) {
    if (!word.empty()) words.emplace_back(word.begin(), word.end());
  }
  return words;
}

// Where the last word of a line starts: after its last blank.
std::size_t last_word_at(std::string_view line) {
  const std::size_t blank = line.rfind(' ');
  return blank == std::string_view::npos ? 0 : blank + 1;
}

}  // namespace

CustomBuildModal::CustomBuildModal(Shell& shell, MenuModel& model)
    : Modal(shell, "custom-build", "Custom Build"), model_(model) {}

std::vector<std::string> CustomBuildModal::suggestions(std::string_view typed) {
  const std::string_view last = typed.substr(last_word_at(typed));
  std::vector<std::string> names;
  for (const OptionSpec& spec : option_table()) {
    if (spec.name.starts_with(last)) names.emplace_back(spec.name);
  }
  return names;
}

std::string CustomBuildModal::complete(std::string_view typed,
                                       std::string_view name) {
  std::string line(typed.substr(0, last_word_at(typed)));
  line += name;
  line += ' ';
  return line;
}

std::expected<Options, std::string> CustomBuildModal::parsed() const {
  const std::vector<std::string> words = words_of(text_);
  auto options = parse_args(words);
  if (!options) return std::unexpected(options.error());
  if (auto problem = check(*options, model_.on_pc())) {
    return std::unexpected(*problem);
  }
  return *options;
}

ftxui::Element CustomBuildModal::body() {
  if (words_of(text_).empty()) {
    return ftxui::paragraph(
               "Type the build's words, or press them below (each completes "
               "the word being typed).") |
           ftxui::dim;
  }
  auto options = parsed();
  if (!options) {
    return ftxui::paragraph(options.error()) | ftxui::color(ftxui::Color::Red);
  }
  std::vector<std::string> line = {"maestro"};
  for (std::string& word : compose_args(*options)) {
    line.push_back(std::move(word));
  }
  return ftxui::paragraph(shell_join(line)) | ftxui::bold;
}

ftxui::Component CustomBuildModal::content() {
  ftxui::InputOption field = ftxui::InputOption::Default();
  field.multiline = false;
  field.placeholder = "max log -j 2";
  ftxui::Component input = ftxui::Input(&text_, field);

  // A button per option, shown while it completes the last word typed.
  ftxui::Components words;
  for (const OptionSpec& spec : option_table()) {
    const std::string name(spec.name);
    ftxui::Component word = ftxui::Button(
        name, [this, name] { text_ = complete(text_, name); },
        ftxui::ButtonOption::Ascii());
    words.push_back(ftxui::Maybe(word, [this, name] {
      return std::ranges::contains(suggestions(text_), name);
    }));
  }
  ftxui::Component guide = ftxui::Container::Horizontal(words);

  ftxui::Component both = ftxui::Container::Vertical({input, guide});
  return ftxui::Renderer(both, [input, guide] {
    ftxui::Elements shown;
    for (std::size_t i = 0; i < guide->ChildCount(); ++i) {
      shown.push_back(guide->ChildAt(i)->Render());
    }
    return ftxui::vbox({
        input->Render() | ftxui::underlined,
        ftxui::hflow(std::move(shown)) | ftxui::frame | ftxui::flex,
    });
  });
}

std::vector<ModalButton> CustomBuildModal::buttons() {
  return {
      ModalButton{
          .id = "build",
          .label = [] { return std::string("Build"); },
          .enabled = [this] { return parsed().has_value(); },
          .press =
              [this] {
                auto options = parsed();
                if (!options) return;
                // A build that waits (one runs) keeps the options it has:
                // finish() says why.
                if (!shell().refuses(MenuAction::kBuild)) {
                  model_.apply(*options);
                }
                shell().finish(MenuAction::kBuild);
              },
      },
      ModalButton{
          .id = "cancel",
          .label = [] { return std::string("Cancel"); },
          .enabled = nullptr,
          .press = [this] { dismiss(); },
      },
  };
}

}  // namespace maestro
