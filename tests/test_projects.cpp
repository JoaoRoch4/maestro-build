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

// The libraries' states as the test sets them, and what the tab asked.
class FakeLibraries : public maestro::LibraryControl {
 public:
  std::map<std::string, LibraryState> states;
  std::vector<std::string> calls;

  LibraryState state(const fs::path& project) override {
    return states.at(project.filename().string());
  }
  std::optional<std::string> start(
      const std::vector<fs::path>& projects) override {
    std::string call = "start";
    for (const fs::path& project : projects) {
      call += " " + project.filename().string();
      states[project.filename().string()] = LibraryState::kBuilding;
    }
    calls.push_back(call);
    return std::nullopt;
  }
  void stop(const fs::path& project) override {
    calls.push_back("stop " + project.filename().string());
    states[project.filename().string()] = LibraryState::kFailed;
  }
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

TEST_CASE("Projects: outdated libraries compile when the tab opens",
          "[projects]") {
  const fs::path root = fs::temp_directory_path() /
                        std::format("maestro-test-libraries-{}", ::getpid());
  fs::remove_all(root);
  const fs::path owl = project(root / "projects" / "OwlView", false);
  library(root / "projects" / "owl-stl");
  library(root / "projects" / "Upper-Level-Vulkan");
  const fs::path file = root / "config" / "maestro.yaml";
  maestro::Config config;
  config.project = owl.string();
  REQUIRE_FALSE(maestro::save_config(file, config).has_value());

  FakeLibraries libraries;
  bool busy = false;
  std::vector<std::string> said;
  const maestro::ProjectLibraries how{
      .control = &libraries,
      .busy = [&busy] { return busy; },
      .say = [&said](const std::string& text) { said.push_back(text); }};
  const auto open = [&] {
    return maestro::ProjectsPage(file, root, root / "none", how);
  };
  constexpr std::string_view kStl = "project-owl-stl";

  // Only the outdated one, in the background; one tried and failed waits
  // for a press.
  libraries.states = {{"owl-stl", LibraryState::kOutdated},
                      {"Upper-Level-Vulkan", LibraryState::kFailed}};
  {
    maestro::ProjectsPage page = open();
    CHECK(control(page.controls(), kStl).label.contains("compiling"));
    CHECK(control(page.controls(), "project-Upper-Level-Vulkan")
              .label.contains("not finished"));
    CHECK(libraries.calls == std::vector<std::string>{"start owl-stl"});
    // The other one waits for it, and the press says so.
    control(page.controls(), "project-Upper-Level-Vulkan").press();
    CHECK(libraries.calls.size() == 1);
    CHECK(said.size() == 1);
    // A press on the one compiling stops it; the next tries again.
    control(page.controls(), kStl).press();
    control(page.controls(), kStl).press();
    CHECK(libraries.calls == std::vector<std::string>{"start owl-stl",
                                                      "stop owl-stl",
                                                      "start owl-stl"});
  }

  // A press never makes a library the project maestro builds.
  const auto saved = maestro::load_config(file);
  REQUIRE(saved.has_value());
  CHECK(saved->project == owl.string());

  // Beside a build nothing starts, and nothing does when all is up to date.
  libraries.calls.clear();
  libraries.states = {{"owl-stl", LibraryState::kOutdated},
                      {"Upper-Level-Vulkan", LibraryState::kBuilt}};
  busy = true;
  {
    maestro::ProjectsPage page = open();
    CHECK(control(page.controls(), kStl).label.contains("outdated"));
    CHECK(libraries.calls.empty());
  }
  busy = false;
  libraries.states["owl-stl"] = LibraryState::kBuilt;
  {
    maestro::ProjectsPage page = open();
    CHECK(control(page.controls(), kStl).label.contains("up to date"));
    CHECK(libraries.calls.empty());
  }
  fs::remove_all(root);
}
