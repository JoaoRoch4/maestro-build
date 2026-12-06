// SPDX-License-Identifier: BSD-3-Clause

// The C++ compiler a build dir was configured with, as CMake wrote it down,
// and the version a clang says it is now. A compiler swapped behind the same
// path (the NDK's clang++ wrapper pointed at a new ~/llvm-<major> by
// termux-patch-ndk.sh) is one ninja doesn't see.

#ifndef MAESTRO_COMPILER_H
#define MAESTRO_COMPILER_H

#include <PCH.h>

namespace maestro {

/** The C++ compiler CMake found for a build dir. */
struct ConfiguredCompiler {
  std::string path;    /**< CMAKE_CXX_COMPILER; empty when not written. */
  std::string version; /**< CMAKE_CXX_COMPILER_VERSION, as `23.1.7`. */

  bool operator==(const ConfiguredCompiler&) const = default;
};

/**
 * The compiler of the newest CMakeFiles/<cmake>/CMakeCXXCompiler.cmake in
 * build_dir (a new CMake writes its own folder beside the old one); nothing
 * when no configure got that far or the file has no version.
 */
[[nodiscard]] std::optional<ConfiguredCompiler> configured_compiler(
    const std::filesystem::path& build_dir);

/** The `X.Y.Z` of a `clang --version` answer; nothing when it isn't clang's. */
[[nodiscard]] std::optional<std::string> clang_version(std::string_view answer);

}  // namespace maestro

#endif  // MAESTRO_COMPILER_H
