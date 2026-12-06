// SPDX-License-Identifier: BSD-3-Clause

#include "buildview.h"

#include <PCH.h>

namespace maestro {

namespace {

// Back to the start of the terminal's line, the line erased: what the floor
// stood on is free again.
constexpr std::string_view kEraseLine = "\r\x1b[2K";

bool digit(char c) { return c >= '0' && c <= '9'; }

bool contains_any_case(std::string_view text, std::string_view word) {
  if (word.size() > text.size()) return false;
  for (std::size_t at = 0; at + word.size() <= text.size(); ++at) {
    if (std::ranges::equal(
            text.substr(at, word.size()), word, [](char a, char b) {
              return std::tolower(static_cast<unsigned char>(a)) ==
                     std::tolower(static_cast<unsigned char>(b));
            })) {
      return true;
    }
  }
  return false;
}

// ninja's `[n/m] ` at the start of text: n and m, and the length taken.
std::optional<std::tuple<int, int, std::size_t>> ninja_progress(
    std::string_view text) {
  if (!text.starts_with('[')) return std::nullopt;
  std::size_t at = 1;
  int done = 0;
  int total = 0;
  const auto number = [&](int& value) {
    const std::size_t from = at;
    while (at < text.size() && digit(text[at])) ++at;
    if (at == from) return false;
    std::from_chars(text.data() + from, text.data() + at, value);
    return true;
  };
  if (!number(done) || at >= text.size() || text[at] != '/') {
    return std::nullopt;
  }
  ++at;
  if (!number(total) || at >= text.size() || text[at] != ']') {
    return std::nullopt;
  }
  ++at;
  if (at < text.size() && text[at] == ' ') ++at;
  return std::tuple{done, total, at};
}

// What a ninja line does, from CMake's and Qt's words for it.
std::string ninja_phase(std::string_view rest) {
  if (rest.contains("cmake_pch")) return "C++ pch";
  if (rest.starts_with("Linking")) return "linker";
  if (rest.contains("Automatic MOC") || rest.contains("AutoMoc") ||
      rest.contains("Running moc") || rest.contains("moc_") ||
      rest.contains("mocs_compilation")) {
    return "qt-moc";
  }
  // qmlcachegen, qmltyperegistrar, qmlimportscanner, qmllint, the QML
  // modules' own sources: all of them say qml somewhere.
  if (contains_any_case(rest, "qml")) return "qml";
  if (rest.contains("rcc") || rest.contains("qrc_")) return "qt-rcc";
  if (rest.starts_with("Building") &&
      (rest.contains("unity_") || rest.contains("/Unity/"))) {
    return "C++ unity";
  }
  if (rest.starts_with("Building C")) return "C++";
  if (rest.contains("Re-running CMake") || rest.contains("Re-checking")) {
    return "cmake";
  }
  if (contains_any_case(rest, "apk")) return "apk";
  return "build";
}

// One UTF-8 character's bytes, from its first.
std::size_t utf8_length(unsigned char first) {
  if (first < 0x80) return 1;
  if ((first >> 5) == 0x6) return 2;
  if ((first >> 4) == 0xE) return 3;
  if ((first >> 3) == 0x1E) return 4;
  return 1;
}

// How many columns text takes: a UTF-8 character is one.
std::size_t columns_of(std::string_view text) {
  std::size_t count = 0;
  for (std::size_t at = 0; at < text.size();
       at += utf8_length(static_cast<unsigned char>(text[at]))) {
    ++count;
  }
  return count;
}

// A duration as Ns under a minute, else m:ss.
std::string short_length(std::int64_t seconds) {
  return seconds < 60 ? std::format("{}s", seconds)
                      : LineColor::length(seconds);
}

void text_maybe_colored(std::ostream& out, LineColor::Kind kind,
                        std::string_view text, bool colored) {
  if (!colored || kind == LineColor::Kind::kPlain) {
    out << text;
    return;
  }
  switch (kind) {
    case LineColor::Kind::kPlain:
      break;
    case LineColor::Kind::kStep:
      out << termcolor::bold << termcolor::cyan;
      break;
    case LineColor::Kind::kDone:
      out << termcolor::green;
      break;
    case LineColor::Kind::kError:
      out << termcolor::bold << termcolor::red;
      break;
    case LineColor::Kind::kWarning:
      out << termcolor::yellow;
      break;
  }
  out << text << termcolor::reset;
}

}  // namespace

BuildView::BuildView(Width width, bool colored)
    : width_(std::move(width)), colored_(colored) {}

std::size_t BuildView::terminal_width() {
  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) {
    return size.ws_col;
  }
  if (const char* columns = std::getenv("COLUMNS")) {
    std::size_t value = 0;
    const std::string_view text(columns);
    if (std::from_chars(text.data(), text.data() + text.size(), value).ec ==
            std::errc() &&
        value > 0) {
      return value;
    }
  }
  return 80;
}

std::string BuildView::phase(std::string_view text, std::string_view current) {
  if (text.starts_with("==> ")) {
    std::string_view name = text.substr(4);
    name = name.substr(0, name.find_first_of(" :;("));
    // `==> <log> (its last N lines)` and tail's `==> <log>; Ctrl+C`.
    if (name.empty() || name.contains('/')) return std::string(current);
    if (name == "configure") return "cmake";
    return std::string(name);
  }
  if (const auto progress = ninja_progress(text)) {
    return ninja_phase(text.substr(std::get<2>(*progress)));
  }
  if (text.starts_with("> Task ") || text.contains("androiddeployqt") ||
      text.starts_with("BUILD SUCCESSFUL")) {
    return "gradle";
  }
  if (text.contains("Running vcpkg install")) return "vcpkg";
  if (text.starts_with("Re-running CMake")) return "cmake";
  return std::string(current);
}

std::string BuildView::cut(std::string_view text, std::size_t columns) {
  std::string kept;
  std::size_t used = 0;
  bool was_cut = false;
  for (std::size_t at = 0; at < text.size();) {
    const char c = text[at];
    if (c == '\x1b') {
      // A CSI escape (`ESC [ ... letter`): a color of the tool's own.
      ++at;
      if (at < text.size() && text[at] == '[') {
        ++at;
        while (at < text.size() &&
               !(text[at] >= '@' && text[at] <= '~' && text[at] != '[')) {
          ++at;
        }
      }
      if (at < text.size()) ++at;
      continue;
    }
    if (c == '\r' || c == '\n') {
      ++at;
      continue;
    }
    const std::size_t length =
        std::min(utf8_length(static_cast<unsigned char>(c)), text.size() - at);
    if (used == columns) {
      was_cut = true;
      break;
    }
    if (c == '\t') {
      kept += ' ';
    } else {
      kept.append(text.substr(at, length));
    }
    ++used;
    at += length;
  }
  if (was_cut && columns > 0) {
    // The last character gives its column to the ellipsis.
    std::size_t last = kept.size();
    while (last > 0 &&
           (static_cast<unsigned char>(kept[last - 1]) & 0xC0) == 0x80) {
      --last;
    }
    if (last > 0) --last;
    kept.resize(last);
    kept += "…";
  }
  return kept;
}

std::optional<std::int64_t> BuildView::seconds_of(std::string_view run) {
  std::int64_t total = 0;
  std::size_t parts = 0;
  while (!run.empty()) {
    const std::size_t colon = run.find(':');
    const std::string_view part = run.substr(0, colon);
    std::int64_t value = 0;
    const auto [end, error] =
        std::from_chars(part.data(), part.data() + part.size(), value);
    if (part.empty() || error != std::errc() ||
        end != part.data() + part.size()) {
      return std::nullopt;
    }
    total = (total * 60) + value;
    ++parts;
    if (colon == std::string_view::npos) break;
    run.remove_prefix(colon + 1);
  }
  if (parts < 2 || parts > 3) return std::nullopt;
  return total;
}

void BuildView::account(std::int64_t at) {
  const std::int64_t spent = std::max<std::int64_t>(0, at - last_at_);
  last_at_ = std::max(last_at_, at);
  const auto found = std::ranges::find(
      spent_, phase_, &std::pair<std::string, std::int64_t>::first);
  if (found == spent_.end()) {
    spent_.emplace_back(phase_, spent);
  } else {
    found->second += spent;
  }
}

void BuildView::line(std::ostream& out, std::string_view raw) {
  std::string_view body = raw;
  while (body.ends_with('\n')) body.remove_suffix(1);
  clear(out);
  if (body.empty()) {
    out << '\n';
    tick(out, elapsed_);
    return;
  }
  const std::optional<LineColor::Stamp> stamp = LineColor::split(body);
  const std::string_view text = stamp ? stamp->text : body;
  std::int64_t at = elapsed_;
  if (stamp) {
    at = seconds_of(stamp->run).value_or(elapsed_);
    account(at);
    elapsed_ = std::max(elapsed_, at);
  }
  phase_ = phase(text, phase_);
  if (const auto progress = ninja_progress(text)) {
    progress_ = std::pair{std::get<0>(*progress), std::get<1>(*progress)};
  } else if (text.starts_with("==> ")) {
    // A new step's ninja starts over.
    progress_.reset();
  }
  const LineColor::Kind kind = LineColor::kind(text);
  if (kind == LineColor::Kind::kError) ++errors_;
  if (kind == LineColor::Kind::kWarning) ++warnings_;

  // One column short of the width: a character in the last one makes some
  // terminals wrap at once.
  const std::size_t room = std::max<std::size_t>(width_(), 2) - 1;
  const std::string seconds = std::format("{:>4}", at);
  const std::string head = std::format("{}: {}: ", seconds, phase_);
  const std::size_t head_columns = columns_of(head);
  if (head_columns >= room) {
    out << cut(head, room) << '\n';
  } else {
    if (colored_) {
      out << termcolor::magenta << seconds << termcolor::reset << ": "
          << termcolor::cyan << phase_ << termcolor::reset << ": ";
    } else {
      out << head;
    }
    text_maybe_colored(out, kind, cut(text, room - head_columns), colored_);
    out << '\n';
  }
  tick(out, elapsed_);
}

void BuildView::tick(std::ostream& out, std::int64_t elapsed) {
  elapsed_ = std::max(elapsed_, elapsed);
  out << kEraseLine;
  if (colored_) {
    out << termcolor::reverse << floor(elapsed_) << termcolor::reset;
  } else {
    out << floor(elapsed_);
  }
  out.flush();
  floor_shown_ = true;
}

void BuildView::clear(std::ostream& out) {
  if (!floor_shown_) return;
  out << kEraseLine;
  floor_shown_ = false;
}

void BuildView::finish(std::ostream& out, std::int64_t total) {
  elapsed_ = std::max(elapsed_, total);
  account(elapsed_);
  clear(out);
  if (colored_) {
    out << termcolor::bold << summary(elapsed_) << termcolor::reset << '\n';
  } else {
    out << summary(elapsed_) << '\n';
  }
  out.flush();
}

std::string BuildView::floor(std::int64_t elapsed) const {
  const std::size_t room = std::max<std::size_t>(width_(), 2) - 1;
  std::string left = phase_;
  if (progress_ && progress_->second > 0) {
    left += std::format(" [{}/{}] {}%", progress_->first, progress_->second,
                        progress_->first * 100 / progress_->second);
  }
  left += std::format(" · {} warnings · {} errors", warnings_, errors_);
  // The stopwatch, the last thing on the line.
  const std::string clock = LineColor::length(elapsed);
  const std::size_t clock_columns = columns_of(clock);
  if (clock_columns + 2 > room) return cut(clock, room);
  left = cut(left, room - clock_columns - 1);
  const std::size_t pad = room - columns_of(left) - clock_columns;
  return left + std::string(pad, ' ') + clock;
}

std::string BuildView::summary(std::int64_t total) const {
  std::string text = std::format("total {}", LineColor::length(total));
  for (const auto& [name, spent] : spent_) {
    if (spent <= 0) continue;
    text += std::format(" · {} {}", name, short_length(spent));
  }
  text += std::format(" · {} warnings · {} errors", warnings_, errors_);
  return cut(text, std::max<std::size_t>(width_(), 2) - 1);
}

}  // namespace maestro
