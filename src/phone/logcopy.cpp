// SPDX-License-Identifier: BSD-3-Clause

#include "logcopy.h"

#include <PCH.h>

#include "linecolor.h"
#include "runlog.h"

namespace maestro {

namespace fs = std::filesystem;

LogCopy::LogCopy(Runner& runner, PhoneAccess access, fs::path downloads)
    : runner_(runner), access_(access), downloads_(std::move(downloads)) {}

std::string LogCopy::copy(const fs::path& log) {
  const auto copy = RunLog::copy_to(log, downloads_);
  if (!copy) return std::format("log not copied: {}", copy.error());
  const std::string file = std::format("log copied: {}", copy->string());
  return access_.on_pc
             ? file
             : std::format("{}; {}", file, to_clipboard(*copy, Part::kLast));
}

std::string LogCopy::copy_error(const fs::path& log) {
  std::ifstream in(log, std::ios::binary);
  if (!in) return std::format("error not copied: can't read {}", log.string());
  const std::string text(std::istreambuf_iterator<char>(in), {});
  const std::optional<std::string> block = error_block(text);
  if (!block) return "no error in the log";
  std::error_code error;
  fs::create_directories(downloads_, error);
  const fs::path copy =
      downloads_ / std::format("{}-error.log", log.stem().string());
  std::ofstream out(copy, std::ios::binary | std::ios::trunc);
  out << *block;
  out.close();
  if (!out)
    return std::format("error not copied: can't write {}", copy.string());
  const std::string file = std::format("error copied: {}", copy.string());
  return access_.on_pc
             ? file
             : std::format("{}; {}", file, to_clipboard(copy, Part::kFirst));
}

std::optional<std::string> LogCopy::error_block(std::string_view text) {
  std::optional<std::size_t> mentioned;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, end - at);
    const std::optional<LineColor::Stamp> stamp = LineColor::split(line);
    const std::string_view said = stamp ? stamp->text : line;
    if (LineColor::starts_error(said)) return std::string(text.substr(at));
    if (!mentioned && LineColor::kind(said) == LineColor::Kind::kError) {
      mentioned = at;
    }
    at = end + 1;
  }
  if (!mentioned) return std::nullopt;
  return std::string(text.substr(*mentioned));
}

std::string LogCopy::to_clipboard(const fs::path& copy, Part part) {
  const bool last = part == Part::kLast;
  // The copy, not the log: Download has the same path in the container and in
  // Termux, where this runs. `timeout`, because termux-clipboard-set waits
  // forever when the Termux:API app isn't there.
  std::vector<std::string> argv = {"timeout", "10"};
  std::ranges::move(
      termux(access_, {"sh", "-c",
                       std::format("{} -c {} \"$1\" | termux-clipboard-set",
                                   last ? "tail" : "head", kClipboardBytes),
                       "sh", copy.string()}),
      std::back_inserter(argv));
  const auto ran = runner_.capture(argv);
  if (!ran || !ran->ok()) return "not on the clipboard (Termux:API?)";
  std::error_code error;
  const std::uintmax_t size = fs::file_size(copy, error);
  return !error && size > kClipboardBytes
             ? std::format("its {} {} KB on the clipboard",
                           last ? "last" : "first", kClipboardBytes / 1000)
             : "its text on the clipboard";
}

}  // namespace maestro
