// SPDX-License-Identifier: BSD-3-Clause

// The project maestro builds, wherever it is run from: the last one it was
// pointed at (the user, 2026-12-01: "faz ele usar o último projeto"),
// changed by `maestro change proj -C <folder>`.

#ifndef MAESTRO_PROJECT_H
#define MAESTRO_PROJECT_H

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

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
 * The project folder at or above start: the first one with a
 * CMakePresets.json and a .git (a folder, or a worktree's file).
 * maestro/ has its own presets but no .git, so from there it finds the app's
 * root. The error says where it looked.
 */
std::expected<std::filesystem::path, std::string> find_project(
    const std::filesystem::path& start);

/**
 * The project a `change proj -C` argument names. The text is a path (a
 * leading `~` is home, a relative one starts at cwd); when no such folder
 * exists and the text is a bare name, the folder of that name beside the
 * current project (`-C QtMediaPlayer-maestro` from `QtMediaPlayer`). Then
 * find_project() on it. current may be empty.
 */
std::expected<std::filesystem::path, std::string> resolve_project(
    std::string_view text, const std::filesystem::path& cwd,
    std::string_view home, const std::filesystem::path& current);

}  // namespace maestro

#endif  // MAESTRO_PROJECT_H
