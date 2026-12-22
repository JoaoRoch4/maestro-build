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
    {ProjectKind::kMaestro, "maestro itself: the Self tab"},
});

std::string_view words_of(ProjectKind kind) {
  const auto* found = std::ranges::find(kKindWords, kind, &KindWords::kind);
  return found == kKindWords.end() ? std::string_view() : found->words;
}

}  // namespace

ProjectsPage::ProjectsPage(fs::path config, fs::path fallback, fs::path self)
    : ListPage("projects", "Projects"),
      config_(std::move(config)),
      fallback_(std::move(fallback)),
      self_(std::move(self)) {}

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
  return items;
}

}  // namespace maestro
