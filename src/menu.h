// SPDX-License-Identifier: BSD-3-Clause

// The menu on the terminal (FTXUI): the arrow keys and Enter, or a touch,
// which Termux sends as a mouse click.

#ifndef MAESTRO_MENU_H
#define MAESTRO_MENU_H

#include <optional>

#include "menu_model.h"

namespace maestro {

/**
 * Shows the menu, full screen, until a button: the action chosen (its
 * arguments: MenuModel::args_for()), or nullopt for Ctrl+C.
 */
std::optional<MenuAction> run_menu(MenuModel& model);

}  // namespace maestro

#endif  // MAESTRO_MENU_H
