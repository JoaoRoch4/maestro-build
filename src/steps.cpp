// SPDX-License-Identifier: BSD-3-Clause

#include "steps.h"

#include <PCH.h>

#include "options.h"
#include "process.h"
#include "project.h"

namespace maestro {

namespace fs = std::filesystem;

StepsPython Steps::python_for(const char* override, bool termux) {
  StepsPython where{
      .python = termux ? std::string(kTermuxPython) : "3.15",
      .environment = termux ? ".venv-termux" : ".venv-linux",
      // uv has no Python for Android: a missing one is an error, not a
      // download that fails further on.
      .downloads = !termux,
  };
  if (override != nullptr && *override != '\0') where.python = override;
  return where;
}

fs::path Steps::home_for(const char* override) {
  if (override != nullptr && *override != '\0') return fs::path(override);
  return maestro_source() / "py";
}

Steps::Steps(fs::path project, StepsPython where, fs::path home,
             fs::path maestro)
    : project_(std::move(project)),
      where_(std::move(where)),
      home_(std::move(home)),
      maestro_(std::move(maestro)) {}

fs::path Steps::self_path() {
  std::error_code error;
  fs::path self = fs::read_symlink("/proc/self/exe", error);
  return error ? fs::path("maestro") : self;
}

std::vector<std::string> Steps::command(
    std::span<const std::string> args) const {
  std::vector<std::string> command = {
      "env", "-C", project_.string(),
      "UV_PROJECT_ENVIRONMENT=" + (home_ / where_.environment).string()};
  if (!where_.downloads) command.emplace_back("UV_PYTHON_DOWNLOADS=never");
  // The steps that are C++ already: the worker runs `maestro step …`.
  command.push_back("MAESTRO_BIN=" + maestro_.string());
  command.push_back("MAESTRO_PROJECT=" + project_.string());
  command.insert(command.end(), {"uv", "run", "--quiet", "--project",
                                 home_.string(), "--python", where_.python,
                                 "python", (home_ / "main.py").string()});
  command.insert(command.end(), args.begin(), args.end());
  return command;
}

int Steps::run(std::span<const std::string> args) const {
  std::error_code error;
  if (!where_.downloads && !fs::exists(where_.python, error)) {
    return fail(std::format("no Python 3.15 at {}: py/'s steps run on it "
                            "(MAESTRO_PYTHON names another)",
                            where_.python),
                1);
  }
  if (!fs::exists(home_ / "main.py", error)) {
    return fail(std::format("no steps at {} (MAESTRO_STEPS_HOME names "
                            "another py/)",
                            home_.string()),
                1);
  }
  std::println(stderr, "maestro: steps {} (not in C++ yet: {})",
               shell_join(args), home_.string());
  auto code = run_foreground(command(args));
  if (!code) return fail(code.error());
  return *code;
}

}  // namespace maestro
