// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_OPTIONSPAGE_H
#define MAESTRO_OPTIONSPAGE_H

#include <PCH.h>

#include "listpage.h"

namespace maestro {

/**
 * The Options tab (the user, 2026-12-12: "Faz um sistema de temas em no
 * menu de configuracoes que esta vazio"): owl's themes, one button each,
 * the one drawn now marked. A press draws maestro in it at once and keeps it
 * in maestro.yaml (config), so the next maestro starts in it.
 */
class OptionsPage : public ListPage {
 public:
  /** The tab, keeping its choices in config (maestro.yaml). */
  explicit OptionsPage(std::filesystem::path config);

 protected:
  std::vector<ListItem> items() override;

 private:
  std::filesystem::path config_;
};

/**
 * Draws maestro in the theme config (maestro.yaml) names; the default when
 * it names none, an unknown one, or can't be read.
 */
void load_theme(const std::filesystem::path& config);

}  // namespace maestro

#endif  // MAESTRO_OPTIONSPAGE_H
