// SPDX-License-Identifier: BSD-3-Clause

#include "maestro.h"

#include <PCH.h>

#include "host.h"
#include "optionspage.h"
#include "process.h"
#include "queries.h"
#include "session.h"
#include "ui.h"

namespace maestro {

Maestro::Maestro(int argc, char** argv) noexcept
    : argv_(argv, argc > 0 ? static_cast<std::size_t>(argc) : 0) {}

int Maestro::run() const noexcept {
  try {
    std::vector<std::string> args;
    if (!argv_.empty()) args.assign(argv_.begin() + 1, argv_.end());
    return run_args(std::move(args));
  } catch (const std::exception& error) {
    std::fputs("maestro: error: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("maestro: error: an unknown exception\n", stderr);
  }
  return 1;
}

int Maestro::run_args(std::vector<std::string> args) const {
  const Host host;
  // Termux's environment where the shell lacks it (Host::missing_environment),
  // for every program maestro runs, here and in its run's own process. Before
  // any thread: a setenv() beside a getenv() is a data race.
  const char* prefix = std::getenv("PREFIX");
  for (const auto& [name, value] : Host::missing_environment(
           host.termux(), prefix == nullptr ? "" : prefix)) {
    setenv(name.c_str(), value.c_str(), 1);
  }
  // The theme the user picked last (the Options tab), for the menu and the
  // build's lines alike.
  load_theme(host.config_path());
  if (const std::optional<int> code = Queries(host).answer(args)) return *code;
  // The terminal's threads (the menu and the questions on one std::jthread,
  // the spinner on another) live as long as the session; this thread does
  // the work.
  TerminalUi ui;
  SystemRunner runner;
  Session session(host, ui, runner);
  return session.run_line(std::move(args));
}

}  // namespace maestro
