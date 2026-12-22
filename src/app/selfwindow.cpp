// SPDX-License-Identifier: BSD-3-Clause

#include "selfwindow.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

SelfRun::SelfRun(Runner& runner, const fs::path& maestro,
                 std::vector<std::string> words)
    : SelfRun(runner, {maestro.string(), "self"}, "--log") {
  head_.insert(head_.end(), std::make_move_iterator(words.begin()),
               std::make_move_iterator(words.end()));
}

SelfRun::SelfRun(Runner& runner, std::vector<std::string> head,
                 std::string log_option)
    : runner_(runner),
      head_(std::move(head)),
      log_option_(std::move(log_option)) {}

SelfRun SelfRun::build_of(Runner& runner, const fs::path& maestro) {
  return {runner, {maestro.string(), "B"}, "-L"};
}

SelfRun SelfRun::libs_of(Runner& runner, const fs::path& maestro,
                         const std::string& name) {
  return {runner, {maestro.string(), "libs", name}, "--log"};
}

std::vector<std::string> SelfRun::command(const fs::path& log) const {
  std::vector<std::string> argv = head_;
  argv.insert(argv.end(), {log_option_, log.string()});
  return argv;
}

std::expected<Front::Started, std::string> SelfRun::start(const fs::path& log) {
  std::error_code error;
  fs::create_directories(log.parent_path(), error);
  // Resume appends to the same log: its new lines start at its end.
  const std::uintmax_t size = fs::file_size(log, error);
  const std::uintmax_t offset = error ? 0 : size;
  auto worker = runner_.start(command(log));
  if (!worker) return std::unexpected(worker.error());
  return Front::Started{.worker = *worker, .log = log, .offset = offset};
}

void SelfRun::stop(const Front::Started& run) {
  // This process's own child, not reaped yet: its pid can't be another's.
  if (run.worker > 0) static_cast<void>(::killpg(run.worker, SIGTERM));
}

}  // namespace maestro
