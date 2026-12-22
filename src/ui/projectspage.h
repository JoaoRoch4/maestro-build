// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_PROJECTSPAGE_H
#define MAESTRO_PROJECTSPAGE_H

#include <PCH.h>

#include "listpage.h"
#include "project.h"

namespace maestro {

/**
 * The Projects tab (the user, 2026-12-22: "cria um menu de projetos
 * ativos"): the projects in the current one's folder (`~/projects` on the
 * phone), one button each with its kind, the current one marked and one
 * with an APK build going on said so. A press makes it maestro's project
 * (config, maestro.yaml), as `maestro change proj -C` does: the menu's Build
 * builds it next. maestro's own tree is shown but built by the Self tab.
 */
class ProjectsPage : public ListPage {
 public:
  /**
   * config: maestro.yaml; fallback: the folder listed when it names no
   * project yet; self: maestro's own tree.
   */
  ProjectsPage(std::filesystem::path config, std::filesystem::path fallback,
               std::filesystem::path self = maestro_source());

 protected:
  std::vector<ListItem> items() override;

 private:
  std::filesystem::path config_;
  std::filesystem::path fallback_;
  std::filesystem::path self_;
  /** The project maestro builds, as the last press or the file says. */
  std::string current_;
};

}  // namespace maestro

#endif  // MAESTRO_PROJECTSPAGE_H
