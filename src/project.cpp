// SPDX-License-Identifier: BSD-3-Clause

#include "project.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

fs::path config_file(const char* xdg_config_home, const char* home) {
  fs::path base;
  if (xdg_config_home != nullptr && *xdg_config_home != '\0') {
    base = xdg_config_home;
  } else {
    base = fs::path(home == nullptr ? "" : home) / ".config";
  }
  return base / "maestro" / "maestro.yaml";
}

fs::path maestro_source() { return fs::path(MAESTRO_SOURCE_DIR); }

fs::path self_path() {
  std::error_code error;
  fs::path self = fs::read_symlink("/proc/self/exe", error);
  return error ? fs::path("maestro") : self;
}

std::expected<fs::path, std::string> find_project(const fs::path& start,
                                                  const fs::path& self) {
  std::error_code error;
  fs::path folder = fs::weakly_canonical(start, error);
  if (error || !fs::is_directory(folder, error)) {
    return std::unexpected(std::format("{} is not a folder", start.string()));
  }
  bool passed_self = false;
  while (true) {
    if (fs::exists(folder / "CMakePresets.json", error) &&
        fs::exists(folder / ".git", error)) {
      // equivalent() is false when self doesn't exist: the same inode, so a
      // link or the other side's path to maestro-build is still itself.
      if (!fs::equivalent(folder, self, error)) return folder;
      passed_self = true;
    }
    if (folder == folder.root_path() || !folder.has_parent_path()) break;
    folder = folder.parent_path();
  }
  return std::unexpected(std::format(
      "{} is not in a project: no folder from it up has a CMakePresets.json "
      "and a .git{}",
      start.string(),
      passed_self ? std::format(" (maestro's own tree, {}, is no project)",
                                self.string())
                  : ""));
}

std::expected<fs::path, std::string> resolve_project(std::string_view text,
                                                     const fs::path& cwd,
                                                     std::string_view home,
                                                     const fs::path& current) {
  if (text.empty()) return std::unexpected("no folder given");
  fs::path path;
  if (text == "~" || text.starts_with("~/")) {
    path = fs::path(home) / text.substr(text.size() > 1 ? 2 : 1);
  } else {
    path = fs::path(text);
  }
  if (path.is_relative()) path = cwd / path;
  std::error_code error;
  const bool bare_name = !text.contains('/') && !text.starts_with('~');
  if (!fs::is_directory(path, error) && bare_name && !current.empty()) {
    const fs::path sibling = current.parent_path() / text;
    if (fs::is_directory(sibling, error)) path = sibling;
  }
  if (!fs::is_directory(path, error)) {
    return std::unexpected(std::format("no folder {}", path.string()));
  }
  return find_project(path);
}

}  // namespace maestro
