// SPDX-License-Identifier: BSD-3-Clause

#include "menu.h"

#include <cstddef>
#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace maestro {

namespace {

using ftxui::Component;
using ftxui::Element;

// One option's row: a checkbox, or its label and a field for its value.
// An option not ported yet is dim.
Component entry_row(MenuModel& model, std::size_t index,
                    std::shared_ptr<bool[]> shown) {
  MenuEntry& entry = model.entries()[index];
  if (entry.spec->takes_value) {
    ftxui::InputOption option = ftxui::InputOption::Default();
    option.multiline = false;
    option.placeholder = std::string(entry.spec->metavar);
    Component input = ftxui::Input(&entry.value, option);
    return ftxui::Renderer(input, [&entry, input] {
      Element row = ftxui::hbox({
          ftxui::text(entry.label() + " "),
          input->Render() | ftxui::underlined | ftxui::flex,
      });
      return entry.enabled ? row : row | ftxui::dim;
    });
  }
  // The checkbox flips a copy (shown[index]); the model decides, as
  // MenuModel::toggle() does for every caller, and the copy follows it.
  shown[index] = entry.checked;
  ftxui::CheckboxOption option = ftxui::CheckboxOption::Simple();
  option.label = entry.label();
  option.checked = &shown[index];
  option.on_change = [&model, index, shown] {
    model.toggle(index);
    shown[index] = model.entries()[index].checked;
  };
  Component checkbox = ftxui::Checkbox(option);
  return ftxui::Renderer(checkbox, [&entry, checkbox] {
    Element row = checkbox->Render();
    return entry.enabled ? row : row | ftxui::dim;
  });
}

}  // namespace

std::optional<MenuAction> run_menu(MenuModel& model) {
  auto app = ftxui::App::Fullscreen();
  std::optional<MenuAction> chosen;
  auto choose = [&app, &chosen](MenuAction action) {
    chosen = action;
    app.Exit();
  };

  const std::size_t count = model.entries().size();
  auto shown = std::make_shared<bool[]>(count);
  ftxui::Components rows;
  for (std::size_t i = 0; i < count; ++i) {
    rows.push_back(entry_row(model, i, shown));
  }
  Component entries = ftxui::Container::Vertical(rows);

  auto button = [](const char* label, std::function<void()> on_click) {
    return ftxui::Button(label, std::move(on_click),
                         ftxui::ButtonOption::Ascii());
  };
  // Build runs only options that can: otherwise it stays, dim, and the
  // problem shows above it.
  Component build = button("Build", [&model, &choose] {
    if (!model.problem()) choose(MenuAction::kBuild);
  });
  Component buttons = ftxui::Container::Horizontal({
      ftxui::Renderer(build,
                      [&model, build] {
                        Element element = build->Render();
                        return model.problem() ? element | ftxui::dim : element;
                      }),
      button("Tail", [&choose] { choose(MenuAction::kTail); }),
      button("Stop", [&choose] { choose(MenuAction::kStop); }),
      button("Usage", [&choose] { choose(MenuAction::kUsage); }),
      button("Quit", [&choose] { choose(MenuAction::kQuit); }),
  });

  Component root = ftxui::Container::Vertical({entries, buttons});
  Component view = ftxui::Renderer(root, [&model, entries, buttons] {
    auto problem = model.problem();
    Element status =
        problem ? ftxui::paragraph(*problem) | ftxui::color(ftxui::Color::Red)
                : ftxui::text("ready") | ftxui::color(ftxui::Color::Green);
    return ftxui::vbox({
               ftxui::text("maestro: OwlView's build") | ftxui::bold |
                   ftxui::center,
               ftxui::separator(),
               entries->Render() | ftxui::vscroll_indicator | ftxui::frame |
                   ftxui::flex,
               ftxui::separator(),
               ftxui::paragraph(model.command_line()) | ftxui::bold,
               status,
               ftxui::separator(),
               buttons->Render() | ftxui::center,
           }) |
           ftxui::border;
  });
  view |= ftxui::CatchEvent([&choose](const ftxui::Event& event) {
    if (event == ftxui::Event::Escape) {
      choose(MenuAction::kQuit);
      return true;
    }
    return false;
  });

  app.Loop(view);
  return chosen;
}

}  // namespace maestro
