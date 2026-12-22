// SPDX-License-Identifier: BSD-3-Clause

#include "npmbuild.h"

#include "project.h"

namespace maestro {

namespace fs = std::filesystem;

NpmBuild::NpmBuild(Runner& runner, PhoneAccess access, fs::path project,
                   std::ostream& out)
    : runner_(runner),
      access_(access),
      project_(std::move(project)),
      out_(out) {}

fs::path NpmBuild::log_path(std::time_t now) const {
  std::tm local{};
  localtime_r(&now, &local);
  std::array<char, 32> stamp{};
  const std::size_t size =
      std::strftime(stamp.data(), stamp.size(), "%Y%m%d-%H%M%S", &local);
  return project_ / "logs" /
         std::format("npm-{}.log", std::string_view(stamp.data(), size));
}

std::optional<std::string> npm_refusal(const Options& options) {
  // A run's own options: the rest are the APK's.
  constexpr auto kOwn =
      std::to_array<std::string_view>({"background", "log-file"});
  std::string named;
  for (const OptionSpec& spec : option_table()) {
    if (std::ranges::contains(kOwn, spec.name)) continue;
    if (!options.has(spec.name) && !options.value(spec.name)) continue;
    named += (named.empty() ? "" : ", ") + display_name(spec);
  }
  if (named.empty()) return std::nullopt;
  return std::format(
      "maestro B in a TypeScript project runs its build, check and deploy "
      "scripts: only -B and -L, not {}",
      named);
}

int NpmBuild::run(const fs::path& log) {
  std::error_code error;
  fs::create_directories(log.parent_path(), error);
  std::ofstream file(log, std::ios::app);
  auto say = [&](std::string_view line) {
    out_ << line << std::flush;
    file << line << std::flush;
  };
  const std::vector<std::string> has = npm_scripts(project_);
  if (!std::ranges::contains(has, "build")) {
    say(std::format("({} has no build script in a package.json)\n== exit 127\n",
                    project_.string()));
    return 127;
  }
  int code = 0;
  for (const std::string_view script : kScripts) {
    if (!std::ranges::contains(has, script)) continue;
    std::vector<std::string> argv = {"npm", "run", "-s", std::string(script)};
    say(std::format("== npm run -s {}\n", script));
    // Natively, Termux's PATH (a job's PATH may be the container's).
    if (access_.natively()) argv = termux(access_, std::move(argv));
    const auto ran = runner_.stream(argv, say);
    if (!ran) say(std::format("({})\n", ran.error()));
    code = ran ? *ran : 127;
    if (code != 0) break;
  }
  say(std::format("== exit {}\n", code));
  return code;
}

}  // namespace maestro
