// SPDX-License-Identifier: BSD-3-Clause

#include "logcopy.h"

#include <PCH.h>

#include "runlog.h"

namespace maestro {

namespace fs = std::filesystem;

LogCopy::LogCopy(Runner& runner, PhoneAccess access, fs::path downloads)
    : runner_(runner), access_(access), downloads_(std::move(downloads)) {}

std::string LogCopy::copy(const fs::path& log) {
  const auto copy = RunLog::copy_to(log, downloads_);
  if (!copy) return std::format("log not copied: {}", copy.error());
  const std::string file = std::format("log copied: {}", copy->string());
  return access_.on_pc ? file
                       : std::format("{}; {}", file, to_clipboard(*copy));
}

std::string LogCopy::to_clipboard(const fs::path& copy) {
  // The copy, not the log: Download has the same path in the container and in
  // Termux, where this runs. `timeout`, because termux-clipboard-set waits
  // forever when the Termux:API app isn't there.
  std::vector<std::string> argv = {"timeout", "10"};
  std::ranges::move(
      termux(access_, {"sh", "-c",
                       std::format("tail -c {} \"$1\" | termux-clipboard-set",
                                   kClipboardBytes),
                       "sh", copy.string()}),
      std::back_inserter(argv));
  const auto ran = runner_.capture(argv);
  if (!ran || !ran->ok()) return "not on the clipboard (Termux:API?)";
  std::error_code error;
  const std::uintmax_t size = fs::file_size(copy, error);
  return !error && size > kClipboardBytes
             ? std::format("its last {} KB on the clipboard",
                           kClipboardBytes / 1000)
             : "its text on the clipboard";
}

}  // namespace maestro
