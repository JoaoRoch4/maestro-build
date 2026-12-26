// SPDX-License-Identifier: BSD-3-Clause

#include "project.h"

#include <PCH.h>

#include "host.h"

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

namespace {

// The folders in folder, by name; none when it can't be read.
std::vector<fs::path> folders_of(const fs::path& folder) {
  std::vector<fs::path> folders;
  std::error_code error;
  for (const fs::directory_entry& entry :
       fs::directory_iterator(folder, error)) {
    if (entry.is_directory(error)) folders.push_back(entry.path());
  }
  std::ranges::sort(folders);
  return folders;
}

}  // namespace

fs::path checkout_of(const fs::path& built, const fs::path& containers) {
  std::error_code error;
  if (fs::is_directory(built, error)) return built;
  for (const fs::path& distro : folders_of(containers)) {
    std::vector<fs::path> homes = folders_of(distro / "rootfs" / "home");
    homes.push_back(distro / "rootfs" / "root");
    for (const fs::path& home : homes) {
      const fs::path checkout = home / "projects" / "maestro-build";
      if (fs::exists(checkout / "CMakePresets.json", error)) return checkout;
    }
  }
  return built;
}

fs::path maestro_source() {
  static const fs::path source = checkout_of(
      MAESTRO_SOURCE_DIR, fs::path(Host::kTermuxPrefix) / "var" / "lib" /
                              "proot-distro" / "containers");
  return source;
}

namespace {

// What maestro reads of a package.json: its scripts by name (rfl skips the
// other fields).
struct PackageJson {
  std::optional<std::map<std::string, std::string>> scripts;
};

std::optional<PackageJson> read_package(const fs::path& folder) {
  std::ifstream in(folder / "package.json");
  if (!in) return std::nullopt;
  const std::string text{std::istreambuf_iterator<char>(in),
                         std::istreambuf_iterator<char>()};
  auto read = rfl::json::read<PackageJson>(text);
  if (!read) return std::nullopt;
  return *read;
}

}  // namespace

ProjectKind project_kind(const fs::path& folder) {
  std::error_code error;
  if (!fs::exists(folder / ".git", error)) return ProjectKind::kNone;
  if (fs::exists(folder / "CMakePresets.json", error)) {
    return ProjectKind::kCMake;
  }
  const std::optional<PackageJson> package = read_package(folder);
  if (package && package->scripts && package->scripts->contains("build")) {
    return ProjectKind::kNpm;
  }
  if (fs::exists(folder / "CMakeLists.txt", error)) {
    std::ifstream in(folder / "build.py");
    const std::string script{std::istreambuf_iterator<char>(in), {}};
    if (script.contains("\"libs\"")) return ProjectKind::kLibrary;
  }
  return ProjectKind::kNone;
}

std::vector<std::string> npm_scripts(const fs::path& folder) {
  std::vector<std::string> names;
  const std::optional<PackageJson> package = read_package(folder);
  if (!package || !package->scripts) return names;
  // A std::map: already sorted.
  for (const auto& [name, command] : *package->scripts) names.push_back(name);
  return names;
}

std::vector<KnownProject> known_projects(const fs::path& folder,
                                         const fs::path& self) {
  std::vector<KnownProject> known;
  std::error_code error;
  for (const fs::directory_entry& entry :
       fs::directory_iterator(folder, error)) {
    if (!entry.is_directory(error)) continue;
    const fs::path path = fs::weakly_canonical(entry.path(), error);
    ProjectKind kind = project_kind(path);
    if (kind == ProjectKind::kNone) continue;
    // equivalent(): the same inode, a link to maestro-build included.
    if (fs::equivalent(path, self, error)) kind = ProjectKind::kMaestro;
    known.push_back({entry.path().filename().string(), path, kind});
  }
  std::ranges::sort(known, {}, &KnownProject::name);
  return known;
}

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
    const ProjectKind kind = project_kind(folder);
    if (kind != ProjectKind::kNone) {
      // equivalent() is false when self doesn't exist: the same inode, so a
      // link or the other side's path to maestro-build is still itself.
      if (!fs::equivalent(folder, self, error)) return folder;
      passed_self = true;
    }
    if (folder == folder.root_path() || !folder.has_parent_path()) break;
    folder = folder.parent_path();
  }
  return std::unexpected(std::format(
      "{} is not in a project: no folder from it up has a CMakePresets.json, "
      "a package.json with a build script or a build.py that fills libs/, and "
      "a .git{}",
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
