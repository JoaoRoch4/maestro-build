// SPDX-License-Identifier: BSD-3-Clause
// The build of a TypeScript project (ProjectKind::kNpm, the userscript's):
// its npm scripts build, check and deploy, logged (the user, 2026-12-22:
// "Faz o maestro compilar o ts do ibh", then "build, check e deploy").
#ifndef MAESTRO_NPMBUILD_H
#define MAESTRO_NPMBUILD_H

#include <PCH.h>

#include "maestrobase.h"
#include "options.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/**
 * `npm run -s <script>` for build, check and deploy, in that order: each
 * only when the project's package.json has it (build always does: it makes
 * the project kNpm), and only after the one before it passed (nothing
 * deployed after a finding). The commands run in the current directory,
 * which Session::enter_project() makes the project, on the side maestro
 * runs: with Termux's PATH in Termux, as is in the container and on a PC,
 * never through native (the node_modules holds TypeScript 7's binary for
 * the side that ran npm ci). Every line goes to out and to the log, which
 * ends with `== exit <code>`, as `maestro self`'s does.
 */
class NpmBuild : public MaestroBase {
 public:
  /** The scripts a build runs, in order. */
  static constexpr auto kScripts =
      std::to_array<std::string_view>({"build", "check", "deploy"});

  NpmBuild(Runner& runner, PhoneAccess access, std::filesystem::path project,
           std::ostream& out);

  /** `logs/npm-<date>.log` in the project, for a build started at now. */
  [[nodiscard]] std::filesystem::path log_path(std::time_t now) const;

  /**
   * The chain, appended to log: 0 when every script passed, the first
   * failing one's code, or 127 when the package has no build script.
   */
  [[nodiscard]] int run(const std::filesystem::path& log);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::filesystem::path project_;
  std::ostream& out_;
};

/** What B does in a TypeScript project, as npm_refusal() says it. */
inline constexpr std::string_view kNpmBuild =
    "a TypeScript project runs its build, check and deploy scripts";

/**
 * Why `maestro B` refuses options in a TypeScript project: every one but -B
 * (background) and -L (the log file) is the APK's. None when there is none.
 */
[[nodiscard]] std::optional<std::string> npm_refusal(
    const Options& options, std::string_view what = kNpmBuild);

}  // namespace maestro

#endif  // MAESTRO_NPMBUILD_H
