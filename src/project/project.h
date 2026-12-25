// SPDX-License-Identifier: BSD-3-Clause

// The project maestro builds, wherever it is run from: the last one it was
// pointed at (the user, 2026-12-01: "faz ele usar o último projeto"),
// changed by `maestro change proj -C <folder>`.

#ifndef MAESTRO_PROJECT_H
#define MAESTRO_PROJECT_H

#include <PCH.h>

namespace maestro {

/**
 * The file maestro keeps its own state in, the project's settings apart.
 * It is `maestro/maestro.yaml` under `$XDG_CONFIG_HOME`, or under
 * `$HOME/.config` without it (Termux's home on the phone); either may be
 * null.
 */
std::filesystem::path config_file(const char* xdg_config_home,
                                  const char* home);

/**
 * The folder maestro was built from (`MAESTRO_SOURCE_DIR`, CMake's source
 * folder): maestro-build itself. For a maestro built in the cloud
 * (maestro-termux.yml), whose folder isn't on this machine, the phone's own
 * checkout (checkout_of()), which `maestro self` then builds.
 */
std::filesystem::path maestro_source();

/**
 * built, while it is a folder here; else the first maestro-build in the
 * projects/ of a container of Termux's (`<containers>/<distro>/rootfs/`, then
 * `root/` or `home/<user>/`), by name; built again without one.
 */
[[nodiscard]] std::filesystem::path checkout_of(
    const std::filesystem::path& built,
    const std::filesystem::path& containers);

/**
 * This program's own path (/proc/self/exe), or "maestro" without one: the
 * front and the worker run its steps with it (`maestro step …`).
 */
std::filesystem::path self_path();

/**
 * What a folder is to maestro (the user, 2026-12-22: "Faz o maestro compilar
 * o ts do ibh e cria um menu de projetos ativos").
 */
enum class ProjectKind : std::uint8_t {
  kNone,  /**< Nothing maestro builds. */
  kCMake, /**< A CMakePresets.json and a .git: the app's (OwlView). */
  /** A package.json with a build script and a .git: the userscript's. */
  kNpm,
  /**
   * A build.py that fills libs/, a CMakeLists.txt and a .git: a library of
   * the user's (owl-stl, vkl), compiled by it (`maestro libs`).
   */
  kLibrary,
  /** maestro's own tree: built by `maestro self`, never the project. */
  kMaestro,
};

/**
 * folder's kind: kCMake, kNpm, kLibrary or kNone (a package.json without a .git
 * is a package inside a project, as OwlView's src/ts; one that doesn't parse is
 * no project). Never kMaestro: known_projects() tells that one.
 */
[[nodiscard]] ProjectKind project_kind(const std::filesystem::path& folder);

/** The names of the scripts in folder's package.json, sorted; none without. */
[[nodiscard]] std::vector<std::string> npm_scripts(
    const std::filesystem::path& folder);

/** A project the Projects tab shows. */
struct KnownProject {
  std::string name; /**< The folder's name. */
  std::filesystem::path path;
  ProjectKind kind = ProjectKind::kNone;

  bool operator==(const KnownProject&) const = default;
};

/**
 * The projects in folder (the one the current project is in: `~/projects`
 * on the phone), by name; self, maestro's own tree, as kMaestro.
 */
[[nodiscard]] std::vector<KnownProject> known_projects(
    const std::filesystem::path& folder,
    const std::filesystem::path& self = maestro_source());

/**
 * The project folder at or above start: the first kCMake, kNpm or
 * kLibrary one (project_kind(); its .git a folder, or a worktree's file),
 * passing over self, maestro's own tree, which has both but is no project to
 * build (the tests name another). A folder with presets and no .git is passed
 * over too. The error says where it looked.
 */
[[nodiscard]] std::expected<std::filesystem::path, std::string> find_project(
    const std::filesystem::path& start,
    const std::filesystem::path& self = maestro_source());

/**
 * The project a `change proj -C` argument names. The text is a path (a
 * leading `~` is home, a relative one starts at cwd); when no such folder
 * exists and the text is a bare name, the folder of that name beside the
 * current project (`-C QtMediaPlayer-maestro` from `QtMediaPlayer`). Then
 * find_project() on it. current may be empty.
 */
[[nodiscard]] std::expected<std::filesystem::path, std::string> resolve_project(
    std::string_view text, const std::filesystem::path& cwd,
    std::string_view home, const std::filesystem::path& current);

}  // namespace maestro

#endif  // MAESTRO_PROJECT_H
