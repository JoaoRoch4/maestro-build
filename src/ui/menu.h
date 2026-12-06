// SPDX-License-Identifier: BSD-3-Clause

// The menu on the terminal (FTXUI): the arrow keys and Enter, or a touch,
// which Termux sends as a mouse click.

#ifndef MAESTRO_MENU_H
#define MAESTRO_MENU_H

#include <PCH.h>

#include "menu_model.h"

namespace maestro {

/**
 * Shows the menu, full screen, until a button: the action chosen (its
 * arguments: MenuModel::args_for()), or nullopt for Ctrl+C. attach, when
 * given, gets the FTXUI app as its loop starts and nullptr as it ends, so
 * another thread can end it (TerminalUi, whose input thread runs this:
 * Ui::menu()).
 */
std::optional<MenuAction> run_menu(
    MenuModel& model, const std::function<void(ftxui::App*)>& attach = nullptr);

}  // namespace maestro

#endif  // MAESTRO_MENU_H
