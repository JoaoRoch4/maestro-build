// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_CUSTOMBUILD_H
#define MAESTRO_CUSTOMBUILD_H

#include <PCH.h>

#include "menu_model.h"
#include "modal.h"
#include "options.h"

namespace maestro {

/**
 * Custom Build (the user, 2026-12-06, AutorTodo.md: "modal. seleciona as
 * flags na hora. Escrevendo com autocomplete e uma lista guia. Ou clicando
 * nas palavras."): a field for the build's words as maestro takes them
 * ("max log -j 2"), under it the options' words that complete the last one
 * typed, each a button, and the command line or what's wrong with it. Build
 * sets the menu's options to them and builds.
 */
class CustomBuildModal : public Modal {
 public:
  CustomBuildModal(Shell& shell, MenuModel& model);

  /**
   * The options' names that complete the last word of typed (a word not
   * finished yet); every name when typed is empty or ends in a blank.
   */
  static std::vector<std::string> suggestions(std::string_view typed);

  /** typed with its last word made name, and a blank after it. */
  static std::string complete(std::string_view typed, std::string_view name);

  /** The words typed, parsed and checked as the run would; the error. */
  [[nodiscard]] std::expected<Options, std::string> parsed() const;

  /** The field's text, as typing it would leave it (agents). */
  void set_text(std::string text) { text_ = std::move(text); }
  [[nodiscard]] const std::string& text() const MAESTRO_LIFETIMEBOUND {
    return text_;
  }

 protected:
  ftxui::Element body() override;
  ftxui::Component content() override;
  std::vector<ModalButton> buttons() override;

 private:
  MenuModel& model_;
  std::string text_;
};

}  // namespace maestro

#endif  // MAESTRO_CUSTOMBUILD_H
