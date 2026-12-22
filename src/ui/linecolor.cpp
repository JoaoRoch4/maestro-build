// SPDX-License-Identifier: BSD-3-Clause

#include "linecolor.h"

#include <PCH.h>

namespace maestro {

namespace {

constexpr std::int64_t kDay = std::int64_t{24} * 60 * 60;

// A CMake probe prints its answer on its own line: "-- Performing Test
// CMAKE_HAVE_LIBC_PTHREAD - Failed" is FindThreads learning that Android's
// libc has the pthreads inside it, in every configure, never a build that
// failed (the user, 2026-12-06: "ignora esse erro do pthreads que é
// rigistrado como erro").
constexpr std::string_view kCMakeProbe = "-- Performing Test ";

// A word's letter, as \b sees one. Only ASCII: a byte of a UTF-8 letter
// beside "error" is rare in a log, and its quotes and arrows are no letters.
bool word_char(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool same_letter(char a, char b) {
  return std::tolower(static_cast<unsigned char>(a)) ==
         std::tolower(static_cast<unsigned char>(b));
}

bool starts_with_any_case(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() &&
         std::ranges::equal(text.substr(0, prefix.size()), prefix, same_letter);
}

// Whether text has word as a whole word, in any case (\bword\b, ignoring
// case): -Werror and "errors" don't have "error".
bool has_word(std::string_view text, std::string_view word) {
  for (std::size_t at = 0; at + word.size() <= text.size(); ++at) {
    if (!starts_with_any_case(text.substr(at), word)) continue;
    const bool open = at == 0 || !word_char(text[at - 1]);
    const std::size_t end = at + word.size();
    const bool close = end == text.size() || !word_char(text[end]);
    if (open && close) return true;
  }
  return false;
}

bool two_digits(std::string_view text, std::size_t at, std::int64_t& value) {
  if (at + 2 > text.size()) return false;
  const auto digit = [](char c) { return c >= '0' && c <= '9'; };
  if (!digit(text[at]) || !digit(text[at + 1])) return false;
  value = ((text[at] - '0') * std::int64_t{10}) + (text[at + 1] - '0');
  return true;
}

bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

// `DD/MM/YYYY ` at the start of body (the stamps' date, since 2026-12-09:
// the user, "a data em padrao internacional tambem d/m/a h/m/s"), into date.
bool stamp_date(std::string_view body, LineColor::Date& date) {
  std::int64_t century = 0;
  std::int64_t years = 0;
  if (body.size() <= 11 || !two_digits(body, 0, date.day) || body[2] != '/' ||
      !two_digits(body, 3, date.month) || body[5] != '/' ||
      !two_digits(body, 6, century) || !two_digits(body, 8, years) ||
      body[10] != ' ') {
    return false;
  }
  date.year = (century * 100) + years;
  return true;
}

// The text in its kind's color.
void text_in(std::ostream& out, LineColor::Kind kind, std::string_view text) {
  switch (kind) {
    case LineColor::Kind::kPlain:
      out << text;
      return;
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

bool LineColor::wanted() { return owl::term::print::colors_wanted(); }

std::optional<LineColor::Stamp> LineColor::split(std::string_view body) {
  Stamp stamp;
  if (Date date; stamp_date(body, date)) {
    stamp.date = date;
    body.remove_prefix(11);
  }
  if (!two_digits(body, 0, stamp.hours) || body.size() < 8 || body[2] != ':' ||
      !two_digits(body, 3, stamp.minutes) || body[5] != ':' ||
      !two_digits(body, 6, stamp.seconds)) {
    return std::nullopt;
  }
  std::size_t at = 8;
  if (at >= body.size() || body[at] != ' ') return std::nullopt;
  while (at < body.size() && body[at] == ' ') ++at;
  const std::size_t run = at;
  while (at < body.size() && !space(body[at])) ++at;
  if (at == run || body.substr(at, 2) != "  ") return std::nullopt;
  stamp.run = body.substr(run, at - run);
  stamp.text = body.substr(at + 2);
  return stamp;
}

LineColor::Kind LineColor::kind(std::string_view text) {
  if (text.starts_with("==> ")) return Kind::kStep;
  if (text.starts_with("Done in ")) return Kind::kDone;
  if (text.starts_with(kCMakeProbe)) return Kind::kPlain;
  if (has_word(text, "error") || has_word(text, "failed") ||
      starts_with_any_case(text, "buildApk: ") ||
      starts_with_any_case(text, "maestro: ")) {
    return Kind::kError;
  }
  if (has_word(text, "warning") || starts_with_any_case(text, "w: ")) {
    return Kind::kWarning;
  }
  return Kind::kPlain;
}

bool LineColor::starts_error(std::string_view text) {
  // "e: " is Kotlin's compiler; "error: " alone is clang's driver and vcpkg.
  static constexpr auto kStarts = std::to_array<std::string_view>(
      {"FAILED: ", "error: ", "CMake Error", "FAILURE: ", "e: "});
  return std::ranges::any_of(kStarts,
                             [text](std::string_view start) {
                               return text.starts_with(start);
                             }) ||
         text.contains(" error: ");
}

std::string LineColor::day(const Date& date) {
  return std::format("{:02}/{:02}/{:04}", date.day, date.month, date.year);
}

std::string LineColor::length(std::int64_t seconds) {
  const std::int64_t whole = std::max<std::int64_t>(0, seconds);
  const std::int64_t hours = whole / 3600;
  const std::int64_t minutes = whole % 3600 / 60;
  const std::int64_t rest = whole % 60;
  if (hours > 0) return std::format("{}:{:02}:{:02}", hours, minutes, rest);
  return std::format("{}:{:02}", minutes, rest);
}

void LineColor::took(std::ostream& out, std::int64_t seconds) {
  const std::string shown =
      seconds < 60 ? std::format("+{}s", seconds) : "+" + length(seconds);
  if (seconds < 1) {
    out << termcolor::dark;
  } else if (seconds < 10) {
    out << termcolor::yellow;
  } else {
    out << termcolor::red;
  }
  out << std::format("{:>6}", shown) << termcolor::reset;
}

void LineColor::paint(std::ostream& out, std::string_view line) {
  // The newlines at the end stay as they are, out of the colors.
  std::string_view body = line;
  while (body.ends_with('\n')) body.remove_suffix(1);
  const std::string_view end = line.substr(body.size());
  const std::optional<Stamp> stamp = split(body);
  if (!stamp) {
    text_in(out, kind(body), body);
    out << end;
    return;
  }
  const std::int64_t now =
      (stamp->hours * 3600) + (stamp->minutes * 60) + stamp->seconds;
  // The first line has nothing before it; past midnight wraps.
  const std::int64_t gap = last_ ? (((now - *last_) % kDay) + kDay) % kDay : 0;
  last_ = now;
  out << termcolor::blue
      << (stamp->date ? day(*stamp->date) + " " : std::string())
      << std::format("{:02}:{:02}:{:02}", stamp->hours, stamp->minutes,
                     stamp->seconds)
      << termcolor::reset << ' ' << termcolor::magenta
      << std::format("{:>6}", stamp->run) << termcolor::reset << ' ';
  took(out, gap);
  out << "  ";
  text_in(out, kind(stamp->text), stamp->text);
  out << end;
}

}  // namespace maestro
