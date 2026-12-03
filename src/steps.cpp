// SPDX-License-Identifier: BSD-3-Clause

#include "steps.h"

#include <PCH.h>

#include "options.h"
#include "process.h"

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

Steps::Steps(fs::path project, StepsPython where)
    : project_(std::move(project)), where_(std::move(where)) {}

std::vector<std::string> Steps::command(
    std::span<const std::string> args) const {
  const fs::path home = project_ / "maestro" / "py";
  std::vector<std::string> command = {
      "env", "UV_PROJECT_ENVIRONMENT=" + (home / where_.environment).string()};
  if (!where_.downloads) command.emplace_back("UV_PYTHON_DOWNLOADS=never");
  command.insert(command.end(), {"uv", "run", "--quiet", "--project",
                                 home.string(), "--python", where_.python,
                                 "python", (home / "main.py").string()});
  command.insert(command.end(), args.begin(), args.end());
  return command;
}

int Steps::run(std::span<const std::string> args) const {
  std::error_code error;
  if (!where_.downloads && !fs::exists(where_.python, error)) {
    return fail(std::format("no Python 3.15 at {}: maestro/py's steps run "
                            "on it (MAESTRO_PYTHON names another)",
                            where_.python),
                1);
  }
  std::println(stderr, "maestro: steps {} (not in C++ yet: maestro/py)",
               shell_join(args));
  auto code = run_foreground(command(args));
  if (!code) return fail(code.error());
  return *code;
}

}  // namespace maestro
