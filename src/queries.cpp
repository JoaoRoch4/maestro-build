// SPDX-License-Identifier: BSD-3-Clause

#include "queries.h"

#include <PCH.h>

#include "options.h"
#include "target.h"

namespace maestro {

std::optional<int> Queries::answer(std::span<const std::string> args) const {
  if (args.size() == 1 && args[0] == "--list-options") {
    list_options();
    return 0;
  }
  if (!args.empty() && args[0] == "--presets") return presets(args.subspan(1));
  if (!args.empty() && args[0] == "--steps-args") {
    return steps_args(args.subspan(1));
  }
  return std::nullopt;
}

void Queries::list_options() {
  for (const OptionSpec& spec : option_table()) {
    std::println(
        "{}\t{}\t{}\t{}\t{}\t{}",
        spec.letter == '\0' ? std::string() : std::string(1, spec.letter),
        spec.name, spec.alias, spec.takes_value ? 1 : 0, spec.metavar,
        spec.stage == Stage::kOwn ? 1 : 0);
  }
}

int Queries::presets(std::span<const std::string> args) const {
  auto parsed = parse_args(args);
  if (!parsed) return fail(parsed.error());
  if (auto error = check(*parsed, on_pc_)) return fail(*error);
  std::string line;
  for (const Target& target : targets_for(*parsed, on_pc_)) {
    if (!line.empty()) line += ' ';
    line += target.preset;
  }
  std::println("{}", line);
  return 0;
}

int Queries::steps_args(std::span<const std::string> args) {
  auto parsed = parse_args(args);
  if (!parsed) return fail(parsed.error());
  for (const std::string& arg : maestro::steps_args(*parsed)) {
    std::println("{}", arg);
  }
  return 0;
}

}  // namespace maestro
