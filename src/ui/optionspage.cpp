// SPDX-License-Identifier: BSD-3-Clause

#include "optionspage.h"

#include <PCH.h>

#include "palette.h"
#include "settings.h"

namespace maestro {

namespace {

namespace color = owl::term::print::color;

// Keeps the theme at index in config, the rest of the file as it was; the
// error, if any.
[[nodiscard]] std::optional<std::string> keep_theme(
    const std::filesystem::path& config, std::size_t index) {
  std::expected<Config, std::string> file = load_config(config);
  if (!file) return file.error();
  file->theme = std::string(color::kThemes.at(index).id);
  return save_config(config, *file);
}

}  // namespace

OptionsPage::OptionsPage(std::filesystem::path config)
    : ListPage("options", "Options"), config_(std::move(config)) {}

std::vector<ListItem> OptionsPage::items() {
  std::vector<ListItem> items;
  for (std::size_t index = 0; index < color::kThemes.size(); ++index) {
    const color::Theme& theme = color::kThemes.at(index);
    items.push_back({
        .id = "theme-" + std::string(theme.id),
        .label =
            [index, &theme] {
              return "Theme: " + std::string(theme.name) +
                     (current_theme() == index ? "  ✓" : "");
            },
        .kind = "exec",
        .shown = nullptr,
        .press =
            [this, index] {
              choose_theme(index);
              // The theme is drawn already; a file that can't be written
              // only loses it for the next start.
              static_cast<void>(keep_theme(config_, index));
            },
    });
  }
  return items;
}

void load_theme(const std::filesystem::path& config) {
  const std::expected<Config, std::string> file = load_config(config);
  choose_theme(file ? color::theme_index(file->theme) : 0);
}

}  // namespace maestro
