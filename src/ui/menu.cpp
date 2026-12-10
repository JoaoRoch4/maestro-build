// SPDX-License-Identifier: BSD-3-Clause

#include "menu.h"

#include <PCH.h>

#include "mainmenu.h"
#include "shell.h"
#include "welcomepage.h"

namespace maestro {

namespace {

using ftxui::Component;

}  // namespace

Component menu_entry_row(MenuModel& model, std::size_t index,
                         std::shared_ptr<bool[]> shown) {
  MenuEntry& entry = model.entries()[index];
  if (entry.spec->takes_value) {
    ftxui::InputOption option = ftxui::InputOption::Default();
    option.multiline = false;
    option.placeholder = std::string(entry.spec->metavar);
    Component input = ftxui::Input(&entry.value, option);
    return ftxui::Renderer(input, [&entry, input] {
      return ftxui::hbox({
          ftxui::text(entry.label() + " "),
          input->Render() | ftxui::underlined | ftxui::flex,
      });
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
  return ftxui::Checkbox(option);
}

std::optional<MenuAction> run_menu(
    MenuModel& model, const std::function<void(ftxui::App*)>& attach) {
  // The window the build has (the user, 2026-12-10: "faz ele abrir com a
  // janela normal mesmo, com a barra lateral"): the main menu on the left,
  // a welcome tab beside it.
  Shell shell(ShellHooks::terminal());
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  shell.open(std::make_unique<WelcomePage>());
  // The keys start in the menu, where Build is.
  shell.apply(FocusMenu{});

  auto app = ftxui::App::Fullscreen();
  // Ctrl+C is the Shell's (Exit's modal), not the end of maestro (FTXUI
  // raises a signal for it by default, and this runs on TerminalUi's input
  // thread).
  app.ForceHandleCtrlC(false);
  if (attach) attach(&app);
  std::optional<MenuAction> chosen = shell.run(app);
  if (attach) attach(nullptr);
  return chosen;
}

}  // namespace maestro
