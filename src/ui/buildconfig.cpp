// SPDX-License-Identifier: BSD-3-Clause

#include "buildconfig.h"

#include <PCH.h>

#include "menu.h"
#include "shell.h"

namespace maestro {

namespace {

// The buttons under the options, as the menu had them.
struct ConfigButton {
  std::string_view id;
  std::string_view label;
  MenuAction action;
};

static constexpr auto kConfigButtons = std::to_array<ConfigButton>({
    {"config-build", "Build", MenuAction::kBuild},
    {"config-tail", "Tail", MenuAction::kTail},
    {"config-stop", "Stop", MenuAction::kStop},
    {"config-usage", "Usage", MenuAction::kUsage},
    {"config-quit", "Quit", MenuAction::kQuit},
});

}  // namespace

BuildConfigPage::BuildConfigPage(Shell& shell, MenuModel& model)
    : Page("build-config", "Build Config"), shell_(shell), model_(model) {}

void BuildConfigPage::press(MenuAction action) {
  // Quit asks first, as Exit does; Build only runs options that can.
  if (action == MenuAction::kQuit) {
    shell_.apply(AskExit{});
    return;
  }
  if (action == MenuAction::kBuild && model_.problem()) return;
  shell_.finish(action);
}

std::vector<Control> BuildConfigPage::controls() {
  std::vector<Control> controls;
  for (const ConfigButton& button : kConfigButtons) {
    controls.push_back(Control{
        .id = std::string(button.id),
        .label = std::string(button.label),
        .press = [this, action = button.action] { press(action); },
    });
  }
  return controls;
}

ftxui::Component BuildConfigPage::make() {
  const std::size_t count = model_.entries().size();
  auto shown = std::make_shared<bool[]>(count);
  ftxui::Components rows;
  for (std::size_t i = 0; i < count; ++i) {
    rows.push_back(menu_entry_row(model_, i, shown));
  }
  ftxui::Component entries = ftxui::Container::Vertical(rows);

  ftxui::Components row;
  for (const ConfigButton& button : kConfigButtons) {
    ftxui::Component pressable = ftxui::Button(
        std::string(button.label),
        [this, action = button.action] { press(action); },
        ftxui::ButtonOption::Ascii());
    // Build stays, dim, while the options can't run; the problem shows
    // above it.
    if (button.action == MenuAction::kBuild) {
      pressable = ftxui::Renderer(pressable, [this, pressable] {
        ftxui::Element element = pressable->Render();
        return model_.problem() ? element | ftxui::dim : element;
      });
    }
    row.push_back(pressable);
  }
  ftxui::Component buttons = ftxui::Container::Horizontal(row);

  ftxui::Component root = ftxui::Container::Vertical({entries, buttons});
  return ftxui::Renderer(root, [this, entries, buttons] {
    auto problem = model_.problem();
    ftxui::Element status =
        problem ? ftxui::paragraph(*problem) | ftxui::color(ftxui::Color::Red)
                : ftxui::text("ready") | ftxui::color(ftxui::Color::Green);
    return ftxui::vbox({
        entries->Render() | ftxui::vscroll_indicator | ftxui::frame |
            ftxui::flex,
        ftxui::separator(),
        ftxui::paragraph(model_.command_line()) | ftxui::bold,
        status,
        ftxui::separator(),
        buttons->Render() | ftxui::center,
    });
  });
}

}  // namespace maestro
