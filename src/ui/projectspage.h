// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_PROJECTSPAGE_H
#define MAESTRO_PROJECTSPAGE_H

#include <PCH.h>

#include "librarycontrol.h"
#include "listpage.h"
#include "project.h"

namespace maestro {

/** What the Projects tab asks of the menu around it; each may be none. */
struct ProjectHooks {
  /** Where the libraries stand; none: their state isn't said. */
  LibraryControl* libraries = nullptr;
  /** A project was picked, and maestro.yaml has it. */
  std::function<void(const std::filesystem::path&)> picked = nullptr;
  /** maestro's own tree was pressed: the Self tab builds it. */
  std::function<void()> self = nullptr;
  /** Why a press picked nothing. */
  std::function<void(const std::string&)> say = nullptr;
};

/**
 * The Projects tab (the user, 2026-12-22: "cria um menu de projetos
 * ativos"): the projects in the current one's folder (`~/projects` on the
 * phone), one button each with its kind, the current one marked and one
 * with an APK build going on said so. A press makes it maestro's project
 * (config, maestro.yaml), as `maestro change proj -C` does, and only that:
 * the menu's Build builds it, in the build's window. Nothing is compiled
 * from here, owl-stl and vkl included, which the tab did by itself for a day
 * (the user, 2026-12-22: "nem é para começar a build, é só para selecionar o
 * projeto mesmo"). maestro's own tree opens the Self tab.
 */
class ProjectsPage : public ListPage {
 public:
  /**
   * config: maestro.yaml; fallback: the folder listed when it names no
   * project yet; self: maestro's own tree.
   */
  ProjectsPage(std::filesystem::path config, std::filesystem::path fallback,
               std::filesystem::path self = maestro_source(),
               ProjectHooks hooks = {});

 protected:
  std::vector<ListItem> items() override;

 private:
  // What known's button says now; building: its APK, as the tab opened.
  [[nodiscard]] std::string label(const KnownProject& known,
                                  bool building) const;
  void pick(const KnownProject& known);

  std::filesystem::path config_;
  std::filesystem::path fallback_;
  std::filesystem::path self_;
  /** The project maestro builds, as the last press or the file says. */
  std::string current_;
  ProjectHooks hooks_;
};

}  // namespace maestro

#endif  // MAESTRO_PROJECTSPAGE_H
