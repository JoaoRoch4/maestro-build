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

TEST_CASE("the steps' code: maestro's own py/, MAESTRO_STEPS_HOME another",
          "[steps]") {
  // maestro-build's py/, not the project's: the steps left the app's repo
  // with maestro (2026-12-03).
  CHECK(Steps::home_for(nullptr) ==
        std::filesystem::path(MAESTRO_SOURCE_DIR) / "py");
  CHECK(Steps::home_for("") ==
        std::filesystem::path(MAESTRO_SOURCE_DIR) / "py");
  CHECK(Steps::home_for("/elsewhere/py") == "/elsewhere/py");
}

TEST_CASE("the steps run from maestro's py/ through uv, never ./buildApk.py",
          "[steps]") {
  const std::vector<std::string> args = {"--max-optimization", "--jobs", "2"};
  // In the project (env -C): main.py takes the cwd as the project's root.
  CHECK(Steps("/p", Steps::python_for(nullptr, true), "/m/py", "/b/maestro")
            .command(args) ==
        std::vector<std::string>{
            "env", "-C", "/p", "UV_PROJECT_ENVIRONMENT=/m/py/.venv-termux",
            "UV_PYTHON_DOWNLOADS=never", "MAESTRO_BIN=/b/maestro",
            "MAESTRO_PROJECT=/p", "uv", "run", "--quiet", "--project", "/m/py",
            "--python", std::string(Steps::kTermuxPython), "python",
            "/m/py/main.py", "--max-optimization", "--jobs", "2"});
  CHECK(Steps("/p", Steps::python_for(nullptr, false), "/m/py", "/b/maestro")
            .command({}) == std::vector<std::string>{
                                "env", "-C", "/p",
                                "UV_PROJECT_ENVIRONMENT=/m/py/.venv-linux",
                                "MAESTRO_BIN=/b/maestro", "MAESTRO_PROJECT=/p",
                                "uv", "run", "--quiet", "--project", "/m/py",
                                "--python", "3.15", "python", "/m/py/main.py"});
}
