// SPDX-License-Identifier: BSD-3-Clause
// The files a project's own folders hold, for the commands that make
// something of each (ShaderBuild, SoundBuild).
#ifndef MAESTRO_SOURCETREE_H
#define MAESTRO_SOURCETREE_H

#include <PCH.h>

namespace maestro {

/**
 * Every file under folder, sorted: no build folder, dependency, hidden
 * folder or link is entered.
 */
[[nodiscard]] std::vector<std::filesystem::path> own_files(
    const std::filesystem::path& folder);

/** A path as the user would type it: from here, when it is under here. */
[[nodiscard]] std::string shown_path(const std::filesystem::path& path);

}  // namespace maestro

#endif  // MAESTRO_SOURCETREE_H
