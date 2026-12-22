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
    {ProjectKind::kMaestro, "maestro itself: opens the Self tab"},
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
    {LibraryState::kOutdated, "outdated"},
    {LibraryState::kBuilding, "compiling"},
    {LibraryState::kFailed, "not finished: libs/maestro-build.log"},
});

std::string_view words_of(LibraryState state) {
  const auto* found = std::ranges::find(kStateWords, state, &StateWords::state);
  return found == kStateWords.end() ? std::string_view() : found->words;
}

}  // namespace

ProjectsPage::ProjectsPage(fs::path config, fs::path fallback, fs::path self,
                           ProjectHooks hooks)
    : ListPage("projects", "Projects"),
      config_(std::move(config)),
      fallback_(std::move(fallback)),
      self_(std::move(self)),
      hooks_(std::move(hooks)) {}

std::string ProjectsPage::label(const KnownProject& known,
                                bool building) const {
  std::string label = std::format("{}  {}", known.name, words_of(known.kind));
  if (known.kind == ProjectKind::kLibrary && hooks_.libraries != nullptr) {
    label += " · ";
    label += words_of(hooks_.libraries->state(known.path));
  }
  if (building) label += " · building";
  if (known.path.string() == current_) label += "  ✓";
  return label;
}

void ProjectsPage::pick(const KnownProject& known) {
  if (known.kind == ProjectKind::kMaestro) {
    if (hooks_.self) hooks_.self();
    return;
  }
  std::expected<Config, std::string> config = load_config(config_);
  std::optional<std::string> problem;
  if (config) {
    config->project = known.path.string();
    problem = save_config(config_, *config);
  } else {
    problem = config.error();
  }
  // The mark moves only once the file holds it.
  if (problem) {
    if (hooks_.say) hooks_.say(*problem);
    return;
  }
  current_ = known.path.string();
  if (hooks_.picked) hooks_.picked(known.path);
}

std::vector<ListItem> ProjectsPage::items() {
  const std::expected<Config, std::string> file = load_config(config_);
  if (file) current_ = file->project;
  const fs::path folder =
      current_.empty() ? fallback_ : fs::path(current_).parent_path();
  std::vector<ListItem> items;
  for (const KnownProject& known : known_projects(folder, self_)) {
    // Asked here, not at every frame: it reads /proc.
    const bool building = known.kind == ProjectKind::kCMake &&
                          Runs(known.path / Runs::kLogs).running().has_value();
    items.push_back({
        .id = "project-" + known.name,
        .label = [this, known, building] { return label(known, building); },
        .kind = "exec",
        .shown = nullptr,
        .press = [this, known] { pick(known); },
    });
  }
  return items;
}

}  // namespace maestro
