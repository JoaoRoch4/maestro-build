// SPDX-License-Identifier: BSD-3-Clause

// The Projects tab (projectspage.h; the user, 2026-12-22: "cria um menu de
// projetos ativos"): the projects beside the current one, the current one
// marked, each with its kind; a press makes it maestro's project
// (maestro.yaml), and maestro's own tree is never one.

#include <PCH.h>

#include "librarycontrol.h"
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

maestro::Control control(const std::vector<maestro::Control>& controls,
                         std::string_view id) {
  const auto found =
      std::ranges::find(controls, std::string(id), &maestro::Control::id);
  REQUIRE(found != controls.end());
  return *found;
}

using maestro::LibraryState;

// Every library's state as the test sets it.
class FakeLibraries : public maestro::LibraryControl {
 public:
  LibraryState now = LibraryState::kOutdated;
  LibraryState state(const fs::path& /*project*/) override { return now; }
};

fs::path library(const fs::path& folder) {
  fs::create_directories(folder / ".git");
  std::ofstream(folder / "CMakeLists.txt") << "\n";
  std::ofstream(folder / "build.py") << "LIBS = ROOT / \"libs\"\n";
  return fs::canonical(folder);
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

TEST_CASE("Projects: a press only picks, a library too", "[projects]") {
  // The user, 2026-12-22: "nem é para começar a build, é só para selecionar
  // o projeto mesmo".
  const fs::path root = fs::temp_directory_path() /
                        std::format("maestro-test-libraries-{}", ::getpid());
  fs::remove_all(root);
  const fs::path owl = project(root / "projects" / "OwlView", false);
  const fs::path self = project(root / "projects" / "maestro-build", false);
  const fs::path stl = library(root / "projects" / "owl-stl");
  const fs::path file = root / "config" / "maestro.yaml";
  maestro::Config config;
  config.project = owl.string();
  REQUIRE_FALSE(maestro::save_config(file, config).has_value());

  FakeLibraries libraries;
  std::vector<fs::path> picked;
  int selfs = 0;
  maestro::ProjectsPage page(
      file, root, self,
      {.libraries = &libraries,
       .picked = [&picked](const fs::path& path) { picked.push_back(path); },
       .self = [&selfs] { ++selfs; }});
  constexpr std::string_view kStl = "project-owl-stl";
  CHECK(control(page.controls(), kStl).label.contains("outdated"));
  CHECK_FALSE(control(page.controls(), kStl).label.contains("✓"));

  control(page.controls(), kStl).press();
  CHECK(control(page.controls(), kStl).label.contains("✓"));
  CHECK_FALSE(control(page.controls(), "project-OwlView").label.contains("✓"));
  CHECK(picked == std::vector<fs::path>{stl});
  CHECK(maestro::load_config(file)->project == stl.string());

  // maestro's own tree opens the Self tab; the project stays.
  control(page.controls(), "project-maestro-build").press();
  CHECK(selfs == 1);
  CHECK(maestro::load_config(file)->project == stl.string());
  fs::remove_all(root);
}
