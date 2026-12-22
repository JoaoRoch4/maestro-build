// SPDX-License-Identifier: BSD-3-Clause
// The user's own libraries (ProjectKind::kLibrary: owl-stl and vkl) compiled
// by their build.py into libs/ (the user, 2026-12-22: "Faz maestro compilar o
// owlstl e vkl na aba projetos e automaticamente se tiver defasado").
#ifndef MAESTRO_LIBRARYBUILD_H
#define MAESTRO_LIBRARYBUILD_H

#include <PCH.h>

#include "librarycontrol.h"
#include "maestrobase.h"
#include "phone.h"
#include "process.h"
#include "project.h"

namespace maestro {

/**
 * `maestro libs [name...]`: each library's `build.py --type release`, one
 * after another (the phone takes one heavy job at a time), on the side that
 * builds (natively on the phone). OwlView doesn't use these files: its
 * configure compiles its own, with its flags (its cmake/ownlibs).
 *
 * Three marks in libs/, which the libraries' .gitignore leaves out: the pid
 * of the maestro compiling, and two empty files dated as the newest source
 * of the last try and of the last good build. Dates, not git: they see an
 * edit not committed yet, and cost no process.
 */
class LibraryBuild : public MaestroBase {
 public:
  /** What it asks of the system; the tests give their own. */
  struct Hooks {
    std::string (*cmdline_of)(pid_t pid); /**< /proc/<pid>/cmdline. */
    bool (*stop)(pid_t pid);              /**< Its group sent a SIGTERM. */
  };
  /** The real ones. */
  static Hooks system_hooks();

  LibraryBuild(Runner& runner, PhoneAccess access, std::ostream& out,
               Hooks hooks = system_hooks());

  /** The last build's whole output: libs/maestro-build.log in project. */
  [[nodiscard]] static std::filesystem::path log_path(
      const std::filesystem::path& project);

  /**
   * The date of project's newest source: every file but the documentation
   * (.md), links, hidden files and what a build leaves (build*, libs, deps,
   * logs, vcpkg_installed, __pycache__).
   */
  [[nodiscard]] static std::filesystem::file_time_type newest_source(
      const std::filesystem::path& project);

  [[nodiscard]] static LibraryState state(const std::filesystem::path& project,
                                          const Hooks& hooks = system_hooks());

  /**
   * The compile of project ended. Not tried again by itself until a source
   * changes (kFailed).
   */
  static void stop(const std::filesystem::path& project,
                   const Hooks& hooks = system_hooks());

  /**
   * The libraries in folder that names name, or without names the outdated
   * ones; the error says which name is no library there.
   */
  [[nodiscard]] static std::expected<std::vector<std::filesystem::path>,
                                     std::string>
  choose(const std::filesystem::path& folder,
         const std::vector<std::string>& names,
         const Hooks& hooks = system_hooks());

  /**
   * Compiles projects in order, one that fails not stopping the next: 0, or
   * the first failure's code. One already being compiled is left alone.
   */
  [[nodiscard]] int run(const std::vector<std::filesystem::path>& projects);

 private:
  [[nodiscard]] int build(const std::filesystem::path& project);

  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
  Hooks hooks_;
};

/** The Projects tab's: `maestro libs <names>` as a process of its own. */
class LibraryRuns : public LibraryControl {
 public:
  /** maestro: this program. */
  LibraryRuns(Runner& runner, std::filesystem::path maestro,
              LibraryBuild::Hooks hooks = LibraryBuild::system_hooks());

  [[nodiscard]] LibraryState state(
      const std::filesystem::path& project) override;
  [[nodiscard]] std::optional<std::string> start(
      const std::vector<std::filesystem::path>& projects) override;
  void stop(const std::filesystem::path& project) override;

 private:
  /** A state and when it was read: the sources aren't walked every frame. */
  struct Known {
    LibraryState state = LibraryState::kBuilt;
    std::chrono::steady_clock::time_point at;
  };

  Runner& runner_;
  std::filesystem::path maestro_;
  LibraryBuild::Hooks hooks_;
  std::map<std::filesystem::path, Known> known_;
};

}  // namespace maestro

#endif  // MAESTRO_LIBRARYBUILD_H
