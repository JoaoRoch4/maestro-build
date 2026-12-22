// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_PROJECTSPAGE_H
#define MAESTRO_PROJECTSPAGE_H

#include <PCH.h>

#include "librarycontrol.h"
#include "listpage.h"
#include "project.h"

namespace maestro {

/** How the Projects tab compiles the libraries; no control: only listed. */
struct ProjectLibraries {
  LibraryControl* control = nullptr;
  /** Whether a build goes on; none: never. */
  std::function<bool()> busy;
  /** Why a press did nothing. */
  std::function<void(const std::string&)> say;
};

/**
 * The Projects tab (the user, 2026-12-22: "cria um menu de projetos
 * ativos"): the projects in the current one's folder (`~/projects` on the
 * phone), one button each with its kind, the current one marked and one
 * with an APK build going on said so. A press makes it maestro's project
 * (config, maestro.yaml), as `maestro change proj -C` does: the menu's Build
 * builds it next. maestro's own tree is shown but built by the Self tab.
 *
 * owl-stl and vkl (ProjectKind::kLibrary) are compiled here, in the
 * background: by themselves when the tab opens and they are outdated (the
 * user's choice, 2026-12-22, asked when), or by a press, which stops one
 * being compiled. Never beside another build: one heavy job at a time.
 */
class ProjectsPage : public ListPage {
 public:
  /**
   * config: maestro.yaml; fallback: the folder listed when it names no
   * project yet; self: maestro's own tree.
   */
  ProjectsPage(std::filesystem::path config, std::filesystem::path fallback,
               std::filesystem::path self = maestro_source(),
               ProjectLibraries libraries = {});

 protected:
  std::vector<ListItem> items() override;

 private:
  // A library's button, and what it does.
  ListItem library_item(const KnownProject& known);
  void press_library(const std::filesystem::path& project);
  // The outdated ones compiled, unless something is being built.
  void start_outdated();
  [[nodiscard]] bool compiling() const;

  std::filesystem::path config_;
  std::filesystem::path fallback_;
  std::filesystem::path self_;
  /** The project maestro builds, as the last press or the file says. */
  std::string current_;
  ProjectLibraries libraries_;
  /** The library projects on the list. */
  std::vector<std::filesystem::path> library_paths_;
};

}  // namespace maestro

#endif  // MAESTRO_PROJECTSPAGE_H
