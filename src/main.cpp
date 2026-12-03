// SPDX-License-Identifier: BSD-3-Clause

// One instance and one call (the user, 2026-12-01: "deixa o main.cpp só com
// uma instância e chamada"). The call's result is the exit code, as the
// app's main returns app.exec(): 2 for a refusal (buildmcp reads it), 130
// for Ctrl+C, the steps' own. Everything else is a class under MaestroBase;
// maestro.h is where it starts.
#include <PCH.h>  // IWYU pragma: keep

#include "maestro.h"

int main(int argc, char** argv) {
  const maestro::Maestro maestro(argc, argv);
  return maestro.run();
}
