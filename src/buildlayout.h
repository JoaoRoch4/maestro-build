// SPDX-License-Identifier: BSD-3-Clause

// Every build dir in one build/ folder (OwlView's 2026-12-03 layout):
// buildapk/layout.py's BuildLayout, in C++.

#ifndef MAESTRO_BUILDLAYOUT_H
#define MAESTRO_BUILDLAYOUT_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * Moves a checkout's build dirs from the old layout (build/ as the preset
 * android's build dir, build-max/, build-debug/... beside it) to the new one
 * (build/build-no-op/, build/build-max/...), once, on the first run after
 * the change: so neither a build nor its unity blocks and caches are lost.
 * Each moved dir is configured again by its next build (ccache keeps that
 * cheap): only CMake's own cache and CMakeFiles/ go, since CMake refuses a
 * cache made in another folder.
 */
class BuildLayout : public MaestroBase {
 public:
  /**
   * What CMake wrote with the build dir's absolute path, removed after a
   * move. The rest stays: vcpkg_installed/, unitybuild/, the ThinLTO
   * cache, lint/.
   */
  static constexpr std::array<std::string_view, 2> kConfigured = {
      "CMakeCache.txt", "CMakeFiles"};

  /** The layout of the project at root. */
  explicit BuildLayout(std::filesystem::path root);

  /** build/ itself is a build dir (the old layout). */
  bool old_everyday() const;
  /** The build-* folders still beside build/, sorted. */
  std::vector<std::filesystem::path> old_dirs() const;
  /** Whether anything is still in the old layout. */
  bool needed() const;

  /**
   * Moves what is in the old layout: what moved ("old/ -> new/"), empty
   * when nothing had to. A dir whose new place is taken stays, and a line
   * on out says so.
   */
  std::vector<std::string> migrate(std::ostream& out);

  /**
   * text with every old layout's build dir named as the new one does:
   * build -> build/build-no-op, build-max -> build/build-max (layout.py's
   * OLD_PATH). A name counts when nothing of a path comes before it and a
   * separator (/ " ' , ; : a space) or the end after it.
   */
  static std::string repoint_text(std::string_view text);

 private:
  /** CMake's cache and files of a moved build dir. */
  static void unconfigure(const std::filesystem::path& folder);
  /**
   * The machine's own files that name a build dir: .qmlls.ini (gitignored,
   * qmlls's buildDir) and a compile_commands.json link in the root.
   */
  void repoint() const;

  std::filesystem::path root_;
  std::filesystem::path build_; /**< root_/build. */
};

}  // namespace maestro

#endif  // MAESTRO_BUILDLAYOUT_H
