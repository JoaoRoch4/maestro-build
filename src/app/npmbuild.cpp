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
