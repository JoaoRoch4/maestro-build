// SPDX-License-Identifier: BSD-3-Clause

#include "runlog.h"

#include <PCH.h>

#include "linecolor.h"
#include "runs.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// RunLog::clock_offset(): set once by the worker's clock thread, read by
// whoever writes a stamp.
std::atomic<std::int64_t> g_clock_offset = 0;

// The local time of when, as localtime_r fills it.
std::tm local(std::time_t when) {
  std::tm parts{};
  localtime_r(&when, &parts);
  return parts;
}

// The digits of text from at, count of them, as a number; nullopt if any
// isn't one.
std::optional<int> digits(std::string_view text, std::size_t at,
                          std::size_t count) {
  int value = 0;
  const std::string_view part = text.substr(at, count);
  const auto [end, error] =
      std::from_chars(part.data(), part.data() + part.size(), value);
  if (error != std::errc() || end != part.data() + part.size() ||
      part.size() != count) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

fs::path RunLog::name_for(const fs::path& logs, std::string_view preset,
                          std::time_t when) {
  const std::tm parts = local(when);
  return logs / std::format("{}{}-{:04}{:02}{:02}-{:02}{:02}{:02}.log",
                            Runs::kPrefix, preset, parts.tm_year + 1900,
                            parts.tm_mon + 1, parts.tm_mday, parts.tm_hour,
                            parts.tm_min, parts.tm_sec);
}

std::optional<std::time_t> RunLog::start_of(const fs::path& log) {
  // -YYYYmmdd-HHMMSS.log at the end of the name.
  constexpr std::size_t kStamp = 15;
  const std::string name = log.filename().string();
  if (!name.ends_with(".log") || name.size() < kStamp + 5) return std::nullopt;
  const std::string_view stamp =
      std::string_view(name).substr(name.size() - 4 - kStamp, kStamp);
  if (name[name.size() - 5 - kStamp] != '-' || stamp[8] != '-') {
    return std::nullopt;
  }
  const auto year = digits(stamp, 0, 4);
  const auto month = digits(stamp, 4, 2);
  const auto day = digits(stamp, 6, 2);
  const auto hour = digits(stamp, 9, 2);
  const auto minute = digits(stamp, 11, 2);
  const auto second = digits(stamp, 13, 2);
  if (!year || !month || !day || !hour || !minute || !second) {
    return std::nullopt;
  }
  std::tm parts{};
  parts.tm_year = *year - 1900;
  parts.tm_mon = *month - 1;
  parts.tm_mday = *day;
  parts.tm_hour = *hour;
  parts.tm_min = *minute;
  parts.tm_sec = *second;
  parts.tm_isdst = -1;  // Whatever local time was then.
  const std::time_t when = std::mktime(&parts);
  if (when == static_cast<std::time_t>(-1)) return std::nullopt;
  return when;
}

void RunLog::prune(const fs::path& logs) {
  const std::vector<fs::path> runs = Runs(logs).files(".log");
  for (std::size_t i = kKept; i < runs.size(); ++i) {
    std::error_code error;
    fs::remove(runs[i], error);
  }
}

std::expected<fs::path, std::string> RunLog::copy_to(const fs::path& log,
                                                     const fs::path& folder) {
  std::ifstream in(log, std::ios::binary);
  if (!in) {
    return std::unexpected(std::format("can't read {}", log.string()));
  }
  std::error_code error;
  fs::create_directories(folder, error);
  fs::path copy = folder / log.filename();
  // Through streams, not fs::copy_file: that one also copies the file's mode,
  // which the phone's shared storage doesn't keep.
  std::ofstream out(copy, std::ios::binary | std::ios::trunc);
  // An empty log leaves operator<< with nothing to write, a failure to it.
  if (out && in.peek() != std::ifstream::traits_type::eof()) out << in.rdbuf();
  out.close();
  if (!out) {
    return std::unexpected(std::format("can't write {}", copy.string()));
  }
  return copy;
}

std::string RunLog::clock(std::time_t when) {
  return day(when) + " " + hour(when);
}

std::string RunLog::hour(std::time_t when) {
  const std::tm parts =
      local(when + static_cast<std::time_t>(g_clock_offset.load()));
  return std::format("{:02}:{:02}:{:02}", parts.tm_hour, parts.tm_min,
                     parts.tm_sec);
}

std::string RunLog::day(std::time_t when) {
  const std::tm parts =
      local(when + static_cast<std::time_t>(g_clock_offset.load()));
  return std::format("{:02}/{:02}/{:04}", parts.tm_mday, parts.tm_mon + 1,
                     parts.tm_year + 1900);
}

void RunLog::set_clock_offset(std::int64_t seconds) {
  g_clock_offset.store(seconds);
}

std::int64_t RunLog::clock_offset() { return g_clock_offset.load(); }

std::string RunLog::prefix(std::time_t now, std::time_t start) {
  return std::format("{} {:>6}  ", clock(now),
                     LineColor::length(std::max<std::int64_t>(
                         0, static_cast<std::int64_t>(now - start))));
}

StampedBuf::StampedBuf(std::vector<std::ostream*> sinks, std::time_t start,
                       Now now)
    : sinks_(std::move(sinks)), start_(start), now_(std::move(now)) {}

StampedBuf::~StampedBuf() { emit(); }

StampedBuf::int_type StampedBuf::overflow(int_type c) {
  if (traits_type::eq_int_type(c, traits_type::eof())) return 0;
  const char letter = traits_type::to_char_type(c);
  pending_ += letter;
  if (letter == '\n') emit();
  return c;
}

std::streamsize StampedBuf::xsputn(const char* text, std::streamsize count) {
  std::string_view rest(text, static_cast<std::size_t>(count));
  while (!rest.empty()) {
    const auto end = rest.find('\n');
    if (end == std::string_view::npos) {
      pending_ += rest;
      break;
    }
    pending_ += rest.substr(0, end + 1);
    emit();
    rest.remove_prefix(end + 1);
  }
  return count;
}

int StampedBuf::sync() {
  emit();
  for (std::ostream* sink : sinks_) sink->flush();
  return 0;
}

void StampedBuf::emit() {
  if (pending_.empty()) return;
  // Blank lines stay blank: they part the steps.
  const bool text = pending_.find_first_not_of(" \t\r\n") != std::string::npos;
  const std::string head =
      at_line_start_ && text ? RunLog::prefix(now_(), start_) : std::string();
  for (std::ostream* sink : sinks_) *sink << head << pending_;
  at_line_start_ = pending_.ends_with('\n');
  pending_.clear();
}

LogTail::LogTail(fs::path log, std::uintmax_t offset)
    : log_(std::move(log)), offset_(offset) {}

void LogTail::read_more() {
  std::ifstream file(log_, std::ios::binary);
  if (!file) return;
  file.seekg(0, std::ios::end);
  const auto size = static_cast<std::uintmax_t>(file.tellg());
  // A log written again from the start (truncated): from its start too.
  if (size < offset_) offset_ = 0;
  if (size == offset_) return;
  file.seekg(static_cast<std::streamoff>(offset_));
  std::string more(size - offset_, '\0');
  file.read(more.data(), static_cast<std::streamsize>(more.size()));
  more.resize(static_cast<std::size_t>(file.gcount()));
  offset_ += more.size();
  pending_ += more;
}

std::vector<std::string> LogTail::lines() {
  read_more();
  std::vector<std::string> found;
  std::size_t start = 0;
  for (auto end = pending_.find('\n'); end != std::string::npos;
       end = pending_.find('\n', start)) {
    found.push_back(pending_.substr(start, end + 1 - start));
    start = end + 1;
  }
  pending_.erase(0, start);
  return found;
}

std::vector<std::string> LogTail::rest() {
  std::vector<std::string> found = lines();
  if (!pending_.empty()) found.push_back(std::exchange(pending_, {}));
  return found;
}

}  // namespace maestro
