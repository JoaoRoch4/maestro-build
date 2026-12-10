// SPDX-License-Identifier: BSD-3-Clause

// The menu on the terminal (FTXUI): the arrow keys and Enter, or a touch,
// which Termux sends as a mouse click.

#ifndef MAESTRO_MENU_H
#define MAESTRO_MENU_H

#include <PCH.h>

#include "menu_model.h"

namespace maestro {

/**
 * Shows the window, full screen (the main menu on the left, the welcome tab
 * beside it), until an item: the action chosen (its
 * arguments: MenuModel::args_for()), or nullopt when the loop ends without one. attach, when
 * given, gets the FTXUI app as its loop starts and nullptr as it ends, so
 * another thread can end it (TerminalUi, whose input thread runs this:
 * Ui::menu()).
 */
std::optional<MenuAction> run_menu(
    MenuModel& model, const std::function<void(ftxui::App*)>& attach = nullptr);

/**
 * Option index's row: a checkbox, or its label and a field for its value.
 * The checkbox flips a copy (shown[index]); the model decides, as
 * MenuModel::toggle() does for every caller, and the copy follows it. The
 * menu and Build Config's tab draw the options with it.
 */
ftxui::Component menu_entry_row(MenuModel& model, std::size_t index,
                                std::shared_ptr<bool[]> shown);

}  // namespace maestro

#endif  // MAESTRO_MENU_H
