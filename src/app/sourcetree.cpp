// SPDX-License-Identifier: BSD-3-Clause

#include "sourcetree.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A folder that holds no source of the project's own.
bool foreign_folder(const fs::path& folder) {
  static constexpr auto kForeign = std::to_array<std::string_view>(
      {"build", "deps", "external", "libs", "logs", "node_modules", "spv",
       "third_party", "vcpkg_installed"});
  const std::string name = folder.filename().string();
  return name.starts_with('.') || name.starts_with("build-") ||
         std::ranges::contains(kForeign, name);
}

}  // namespace

std::vector<fs::path> own_files(const fs::path& folder) {
  std::vector<fs::path> found;
  std::error_code error;
  fs::recursive_directory_iterator entry(
      folder, fs::directory_options::skip_permission_denied, error);
  for (; !error && entry != fs::recursive_directory_iterator();
       entry.increment(error)) {
    std::error_code gone;
    if (entry->is_directory(gone)) {
      if (foreign_folder(entry->path())) entry.disable_recursion_pending();
      continue;
    }
    if (entry->is_symlink(gone) || !entry->is_regular_file(gone)) continue;
    found.push_back(entry->path());
  }
  std::ranges::sort(found);
  return found;
}

std::string shown_path(const fs::path& path) {
  std::error_code error;
  const fs::path near = path.lexically_relative(fs::current_path(error));
  return near.empty() || *near.begin() == ".." ? path.string() : near.string();
}

}  // namespace maestro
