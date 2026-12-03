// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "steps.h"

using maestro::Steps;
using maestro::StepsPython;

TEST_CASE("the steps' Python: Termux's own build, uv's elsewhere", "[steps]") {
  CHECK(Steps::python_for(nullptr, /*termux=*/true) ==
        StepsPython{.python = std::string(Steps::kTermuxPython),
                    .environment = ".venv-termux",
                    .downloads = false});
  CHECK(Steps::python_for(nullptr, /*termux=*/false) ==
        StepsPython{
            .python = "3.15", .environment = ".venv-linux", .downloads = true});
  // MAESTRO_PYTHON names another; an empty one doesn't.
  CHECK(Steps::python_for("/opt/py/bin/python3.15", true).python ==
        "/opt/py/bin/python3.15");
  CHECK(Steps::python_for("", true).python == Steps::kTermuxPython);
}

TEST_CASE("the steps run from maestro/py through uv, never ./buildApk.py",
          "[steps]") {
  const std::vector<std::string> args = {"--max-optimization", "--jobs", "2"};
  CHECK(Steps("/p", Steps::python_for(nullptr, true)).command(args) ==
        std::vector<std::string>{
            "env", "UV_PROJECT_ENVIRONMENT=/p/maestro/py/.venv-termux",
            "UV_PYTHON_DOWNLOADS=never", "uv", "run", "--quiet", "--project",
            "/p/maestro/py", "--python", std::string(Steps::kTermuxPython),
            "python", "/p/maestro/py/main.py", "--max-optimization", "--jobs",
            "2"});
  CHECK(Steps("/p", Steps::python_for(nullptr, false)).command({}) ==
        std::vector<std::string>{
            "env", "UV_PROJECT_ENVIRONMENT=/p/maestro/py/.venv-linux", "uv",
            "run", "--quiet", "--project", "/p/maestro/py", "--python", "3.15",
            "python", "/p/maestro/py/main.py"});
}
