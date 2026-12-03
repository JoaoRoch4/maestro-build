// SPDX-License-Identifier: BSD-3-Clause

#include "maestro.h"

#include <PCH.h>

#include "host.h"
#include "queries.h"
#include "session.h"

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
  if (const std::optional<int> code = Queries(host).answer(args)) return *code;
  Session session(host);
  return session.run_line(std::move(args));
}

}  // namespace maestro
