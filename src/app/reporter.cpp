// SPDX-License-Identifier: BSD-3-Clause

#include "reporter.h"

#include <PCH.h>

namespace maestro {

int Reporter::fail(std::string_view message, int code) {
  std::println(stderr, "maestro: error: {}", message);
  return code;
}

}  // namespace maestro
