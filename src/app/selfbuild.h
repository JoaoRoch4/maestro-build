// SPDX-License-Identifier: BSD-3-Clause

// `maestro self`: maestro rebuilt from its own sources, logged, and the new
// binary opened in this one's place (the user, 2026-12-05: "faz o maestro
// se recompilar o proprio codigo com log e fechar abrir o novo exe", "com
// maestro self").

#ifndef MAESTRO_SELFBUILD_H
#define MAESTRO_SELFBUILD_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/**
 * Where the commands of `maestro self` run: where maestro runs, in native
 * Termux (termux(): through native from the container), or in the proot's
 * Fedora from Termux (`proot-distro login`; the user, 2026-12-10: "Faz o um
 * comando maestro self proot-fedora para compilar um executavel aarch no
 * proot").
 */
enum class SelfShell : std::uint8_t { kHere, kTermux, kProot };

/**
 * Where maestro builds itself: a configure preset of its CMakePresets.json
 * and its build folder, the tests' own preset and folder beside them (the
 * user, 2026-12-06: "todos os testes tem que ter build propria"), and
 * where the commands run.
 */
struct SelfPreset {
  std::string_view name;
  std::string_view build_dir;
  std::string_view tests_name;
  std::string_view tests_dir;
  SelfShell shell = SelfShell::kHere;

  bool operator==(const SelfPreset&) const = default;
};

/**
 * A folder of a proot-distro container as Termux sees it: the container
 * (`fedora`), the user whose home holds the folder (empty outside any
 * home: root), and the folder as the container sees it.
 */
struct ProotPlace {
  std::string distro;
  std::string user;
  std::filesystem::path inside;

  bool operator==(const ProotPlace&) const = default;
};

/**
 * Where folder, seen from Termux, is in its container:
 * `<…>/proot-distro/containers/<distro>/rootfs/home/<user>/…` gives distro,
 * user and `/home/<user>/…`. Nothing for a folder outside any container.
 */
[[nodiscard]] std::optional<ProotPlace> proot_place(
    const std::filesystem::path& folder);

/**
 * Whether `maestro self` builds and runs the tests (`maestro self test`)
 * before the program: the user, 2026-12-06, "primeiro tira os testes da
 * build padrao", then "adiciona um maestro self test que compila com os
 * testes".
 */
enum class SelfTests : std::uint8_t { kSkip, kFirst };

/**
 * maestro's own build, CLAUDE.md's chain: with SelfTests::kFirst, the
 * tests' build and its ctest; then the program's build and its install.
 * Each folder is configured when it has no cache yet, built at kJobs, and
 * each step runs only after the one before it passed (an install after a
 * failed build or failed tests would copy the old or an unproven binary).
 * Every line goes to the terminal and to the log, which ends with
 * `== exit <code>`, as maestromcp's selfbuild.py reads it.
 */
class SelfBuild : public MaestroBase {
 public:
  /** Termux's maestro (Bionic, libc++): the termux preset, natively. */
  static constexpr SelfPreset kTermux{"termux", "build-termux", "termux-tests",
                                      "build-termux-tests", SelfShell::kTermux};
  /**
   * The proot's maestro (glibc, libstdc++): the fedora preset, in the
   * container itself (the user, 2026-12-06: "faz a build do proot fedora").
   */
  static constexpr SelfPreset kFedora{"fedora", "build-fedora", "fedora-tests",
                                      "build-fedora-tests"};
  /**
   * The proot's maestro built from Termux (`maestro self proot-fedora`):
   * the fedora preset, each command in the container through
   * `proot-distro login`, on the sources as the container sees them.
   */
  static constexpr SelfPreset kProotFedora{"fedora", "build-fedora",
                                           "fedora-tests", "build-fedora-tests",
                                           SelfShell::kProot};
  /** CLAUDE.md: -j 3 on the phone (lmkd kills Termux when memory ends). */
  static constexpr int kJobs = 3;

  /**
   * preset: the one the running binary came from (kTermux on Android,
   * kFedora in the container), so the new binary replaces it; tests: the
   * tests' build and ctest first, or none; source:
   * maestro's sources (maestro_source()); self: the running binary
   * (self_path(), read before the install replaces it), or empty when the
   * build installs another one (kProotFedora from Termux).
   */
  SelfBuild(Runner& runner, PhoneAccess access, SelfPreset preset,
            SelfTests tests, std::filesystem::path source,
            std::filesystem::path self, std::ostream& out);

  /** `logs/self-<date>.log` in the sources, for a build started at now. */
  [[nodiscard]] std::filesystem::path log_path(std::time_t now) const;
  /**
   * The chain, logged in log: 0 when every step passed, else the first
   * failing step's code. A running binary can't be written over (Linux's
   * "Text file busy") but can be renamed: outside the build folder, self
   * is moved to `<self>.old` before the install and removed after it, or
   * put back when the install fails or writes elsewhere. With
   * kProotFedora, 127 when the sources are in no container.
   */
  [[nodiscard]] int run(const std::filesystem::path& log);

 private:
  /**
   * The install, the running binary moved aside around it (see run()):
   * install runs the command and says its exit code.
   */
  [[nodiscard]] int install_over_self(
      const std::filesystem::path& build, const std::function<int()>& install,
      const std::function<void(std::string_view)>& say);

  Runner& runner_;
  PhoneAccess access_;
  SelfPreset preset_;
  SelfTests tests_;
  std::filesystem::path source_;
  std::filesystem::path self_;
  std::ostream& out_;
};

}  // namespace maestro

#endif  // MAESTRO_SELFBUILD_H
