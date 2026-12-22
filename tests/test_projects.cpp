// SPDX-License-Identifier: BSD-3-Clause

// The Projects tab (projectspage.h; the user, 2026-12-22: "cria um menu de
// projetos ativos"): the projects beside the current one, the current one
// marked, each with its kind; a press makes it maestro's project
// (maestro.yaml), and maestro's own tree is never one.

#include <PCH.h>

#include "listpage.h"
#include "projectspage.h"
#include "settings.h"

namespace fs = std::filesystem;

namespace {

fs::path project(const fs::path& folder, bool npm) {
  fs::create_directories(folder / ".git");
  if (npm) {
    std::ofstream(folder / "package.json") << R"({"scripts": {"build": "b"}})";
  } else {
    std::ofstream(folder / "CMakePresets.json") << "{}\n";
  }
  return fs::canonical(folder);
}

const maestro::Control& control(const std::vector<maestro::Control>& controls,
                                std::string_view id) {
  const auto found =
      std::ranges::find(controls, std::string(id), &maestro::Control::id);
  REQUIRE(found != controls.end());
  return *found;
}

}  // namespace

TEST_CASE("Projects: the ones beside the current, a press picks one",
          "[projects]") {
  const fs::path root = fs::temp_directory_path() /
                        std::format("maestro-test-projects-{}", ::getpid());
  fs::remove_all(root);
  const fs::path owl = project(root / "projects" / "OwlView", false);
  const fs::path ibh = project(root / "projects" / "ImageBoardHelper", true);
  const fs::path self = project(root / "projects" / "maestro-build", false);
  const fs::path file = root / "config" / "maestro" / "maestro.yaml";
  maestro::Config config;
  config.project = owl.string();
  REQUIRE_FALSE(maestro::save_config(file, config).has_value());

  maestro::ProjectsPage page(file, root / "elsewhere", self);
  std::vector<maestro::Control> controls = page.controls();
  REQUIRE(controls.size() == 3);
  CHECK(control(controls, "project-OwlView").label.contains("✓"));
  CHECK(control(controls, "project-OwlView").label.contains("APK"));
  CHECK_FALSE(
      control(controls, "project-ImageBoardHelper").label.contains("✓"));
  CHECK(control(controls, "project-ImageBoardHelper")
            .label.contains("TypeScript"));
  CHECK(control(controls, "project-maestro-build").label.contains("Self"));

  control(controls, "project-ImageBoardHelper").press();
  auto saved = maestro::load_config(file);
  REQUIRE(saved.has_value());
  CHECK(saved->project == ibh.string());
  // The mark moves to the pick.
  controls = page.controls();
  CHECK(control(controls, "project-ImageBoardHelper").label.contains("✓"));
  CHECK_FALSE(control(controls, "project-OwlView").label.contains("✓"));

  // maestro's own tree is built by the Self tab: never the project.
  control(controls, "project-maestro-build").press();
  saved = maestro::load_config(file);
  REQUIRE(saved.has_value());
  CHECK(saved->project == ibh.string());

  // No project yet: the fallback folder's projects.
  maestro::Config none;
  REQUIRE_FALSE(maestro::save_config(file, none).has_value());
  maestro::ProjectsPage fresh(file, root / "projects", self);
  CHECK(fresh.controls().size() == 3);
  fs::remove_all(root);
}
