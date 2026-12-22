// SPDX-License-Identifier: BSD-3-Clause

#include "projectspage.h"

#include <PCH.h>

#include "runs.h"
#include "settings.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// What each kind builds, as the button says it.
struct KindWords {
  ProjectKind kind;
  std::string_view words;
};

constexpr auto kKindWords = std::to_array<KindWords>({
    {ProjectKind::kCMake, "APK (CMake)"},
    {ProjectKind::kNpm, "TypeScript (npm: build, check, deploy)"},
    {ProjectKind::kLibrary, "library (.a, in its libs/)"},
    {ProjectKind::kMaestro, "maestro itself: the Self tab"},
});

std::string_view words_of(ProjectKind kind) {
  const auto* found = std::ranges::find(kKindWords, kind, &KindWords::kind);
  return found == kKindWords.end() ? std::string_view() : found->words;
}

// Where a library stands, as its button says it.
struct StateWords {
  LibraryState state;
  std::string_view words;
};

constexpr auto kStateWords = std::to_array<StateWords>({
    {LibraryState::kBuilt, "up to date"},
    {LibraryState::kOutdated, "outdated: a press compiles it"},
    {LibraryState::kBuilding, "compiling: a press stops it"},
    {LibraryState::kFailed,
     "not finished: libs/maestro-build.log; a press tries again"},
});

std::string_view words_of(LibraryState state) {
  const auto* found = std::ranges::find(kStateWords, state, &StateWords::state);
  return found == kStateWords.end() ? std::string_view() : found->words;
}

}  // namespace

ProjectsPage::ProjectsPage(fs::path config, fs::path fallback, fs::path self,
                           ProjectLibraries libraries)
    : ListPage("projects", "Projects"),
      config_(std::move(config)),
      fallback_(std::move(fallback)),
      self_(std::move(self)),
      libraries_(std::move(libraries)) {}

bool ProjectsPage::compiling() const {
  return std::ranges::any_of(library_paths_, [this](const fs::path& path) {
    return libraries_.control->state(path) == LibraryState::kBuilding;
  });
}

void ProjectsPage::start_outdated() {
  if (libraries_.control == nullptr || compiling()) return;
  if (libraries_.busy && libraries_.busy()) return;
  std::vector<fs::path> outdated;
  for (const fs::path& path : library_paths_) {
    if (libraries_.control->state(path) == LibraryState::kOutdated) {
      outdated.push_back(path);
    }
  }
  // One that doesn't start stays "outdated"; a press says why.
  if (!outdated.empty()) static_cast<void>(libraries_.control->start(outdated));
}

void ProjectsPage::press_library(const fs::path& project) {
  if (libraries_.control == nullptr) return;
  if (libraries_.control->state(project) == LibraryState::kBuilding) {
    libraries_.control->stop(project);
    return;
  }
  const bool busy = compiling() || (libraries_.busy && libraries_.busy());
  const std::optional<std::string> refused =
      busy ? std::optional<std::string>(
                 "Another build is running: this one can start after it.")
           : libraries_.control->start({project});
  if (refused && libraries_.say) libraries_.say(*refused);
}

ListItem ProjectsPage::library_item(const KnownProject& known) {
  return {
      .id = "project-" + known.name,
      .label =
          [this, known] {
            std::string label =
                std::format("{}  {}", known.name, words_of(known.kind));
            if (libraries_.control != nullptr) {
              label += " · ";
              label += words_of(libraries_.control->state(known.path));
            }
            return label;
          },
      .kind = "exec",
      .shown = nullptr,
      .press = [this, known] { press_library(known.path); },
  };
}

std::vector<ListItem> ProjectsPage::items() {
  const std::expected<Config, std::string> file = load_config(config_);
  if (file) current_ = file->project;
  const fs::path folder =
      current_.empty() ? fallback_ : fs::path(current_).parent_path();
  std::vector<ListItem> items;
  library_paths_.clear();
  bool app_building = false;
  for (const KnownProject& known : known_projects(folder, self_)) {
    if (known.kind == ProjectKind::kLibrary) {
      library_paths_.push_back(known.path);
      items.push_back(library_item(known));
      continue;
    }
    // Asked here, not at every frame: it reads /proc.
    const bool building = known.kind == ProjectKind::kCMake &&
                          Runs(known.path / Runs::kLogs).running().has_value();
    app_building = app_building || building;
    items.push_back({
        .id = "project-" + known.name,
        .label =
            [this, known, building] {
              return std::format("{}  {}{}{}", known.name, words_of(known.kind),
                                 building ? " · building" : "",
                                 known.path.string() == current_ ? "  ✓" : "");
            },
        .kind = "exec",
        .shown = nullptr,
        .press =
            [this, known] {
              if (known.kind == ProjectKind::kMaestro) return;
              std::expected<Config, std::string> config = load_config(config_);
              if (!config) return;
              config->project = known.path.string();
              // The mark moves only once the file holds it.
              if (!save_config(config_, *config)) current_ = config->project;
            },
    });
  }
  // The list is made once, when the tab opens.
  if (!app_building) start_outdated();
  return items;
}

}  // namespace maestro
