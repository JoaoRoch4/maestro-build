// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_BUILDCONFIG_H
#define MAESTRO_BUILDCONFIG_H

#include <PCH.h>

#include "menu_model.h"
#include "page.h"

namespace maestro {

class Shell;

/**
 * Build Config (the user, 2026-12-06, AutorTodo.md: "aba. Abre uma nova com
 * exatamente o que tem no app hoje"): the menu maestro had until then, in a
 * tab. One row per option (a checkbox, or a field for its value), the
 * command line they make, what's wrong with them, and the buttons Build,
 * Tail, Stop, Usage and Quit, which do what they did.
 */
class BuildConfigPage : public Page {
 public:
  BuildConfigPage(Shell& shell, MenuModel& model);

  std::vector<Control> controls() override;

 protected:
  ftxui::Component make() override;

 private:
  // A button's action: Build only when the options can run, Quit as Exit.
  void press(MenuAction action);

  Shell& shell_;
  MenuModel& model_;
};

}  // namespace maestro

#endif  // MAESTRO_BUILDCONFIG_H
