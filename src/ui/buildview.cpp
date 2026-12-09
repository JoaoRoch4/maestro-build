// SPDX-License-Identifier: BSD-3-Clause

#include "buildview.h"

#include <PCH.h>

namespace maestro {

namespace {

// Everything from the cursor to the screen's end erased.
constexpr std::string_view kEraseBelow = "\x1b[J";

// The cursor to the screen's top left corner.
constexpr std::string_view kHome = "\x1b[H";

// npm's spinner, the TerminalUi's frames (src/ui/ui.cpp): a step each tick.
constexpr auto kSpinnerFrames = std::to_array<std::string_view>(
    {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"});

constexpr std::int64_t kSecondsInDay = std::int64_t{24} * 60 * 60;

// The done messages kept for drawing the screen again: more than any
// terminal's rows.
constexpr std::size_t kKeptEntries = 512;

// The background by how long a message took (the user, 2026-12-09: "De cor
// de fundo verde ameralo de até vinho escuro +5m dependo do tempo +15m
// vermelho 255"; from five to fifteen minutes the wine grows lighter to the
// red, the user's choice): each stop's color at its second, and between two
// stops a mix of both.
struct HeatStop {
  std::int64_t from;
  BuildView::Rgb rgb;
};

constexpr auto kHeatStops = std::to_array<HeatStop>({
    {.from = 0, .rgb = {.r = 25, .g = 135, .b = 45}},    // green
    {.from = 150, .rgb = {.r = 220, .g = 190, .b = 0}},  // yellow
    {.from = 300, .rgb = {.r = 94, .g = 18, .b = 36}},   // dark wine
    {.from = 900, .rgb = {.r = 255, .g = 0, .b = 0}},    // red 255
});

static_assert(kHeatStops.front().from == 0);

constexpr BuildView::Rgb heat_of(std::int64_t seconds) {
  const std::int64_t at = std::max<std::int64_t>(seconds, 0);
  const auto next = std::ranges::find_if(
      kHeatStops, [at](const HeatStop& stop) { return stop.from > at; });
  if (next == kHeatStops.end()) return kHeatStops.back().rgb;
  const HeatStop& to = *next;
  const HeatStop& from = *std::prev(next);
  const auto mix = [&](std::uint8_t a, std::uint8_t b) {
    return static_cast<std::uint8_t>(
        a + ((b - a) * (at - from.from) / (to.from - from.from)));
  };
  return {.r = mix(from.rgb.r, to.rgb.r),
          .g = mix(from.rgb.g, to.rgb.g),
          .b = mix(from.rgb.b, to.rgb.b)};
}

// termcolor's 24-bit colors are templates (the color is in the escape the
// function writes), so the gradient is a table of shades made when maestro
// compiles: one each kShadeStep seconds, up to the last stop.
constexpr std::int64_t kShadeStep = 15;
constexpr std::size_t kShadeCount =
    static_cast<std::size_t>(kHeatStops.back().from / kShadeStep) + 1;

// A termcolor manipulator: a color or a weight written to the stream.
using Paint = std::ostream& (*)(std::ostream&);

// A shade's background and the text that reads on it.
struct Shade {
  Paint background;
  Paint foreground;
};

// Whether black reads better than white on rgb: its brightness as the eye
// weighs the three (ITU-R BT.601), out of 255.
constexpr bool light(BuildView::Rgb rgb) {
  return ((299 * rgb.r) + (587 * rgb.g) + (114 * rgb.b)) / 1000 >= 140;
}

template <std::size_t kIndex>
constexpr Shade shade_at() {
  constexpr BuildView::Rgb kRgb =
      heat_of(static_cast<std::int64_t>(kIndex) * kShadeStep);
  return {.background = &termcolor::on_color<kRgb.r, kRgb.g, kRgb.b, char>,
          .foreground = light(kRgb)
                            ? Paint{&termcolor::color<0, 0, 0, char>}
                            : Paint{&termcolor::color<255, 255, 255, char>}};
}

template <std::size_t... kIndex>
constexpr std::array<Shade, sizeof...(kIndex)> make_shades(
    std::index_sequence<kIndex...> /*indices*/) {
  return {{shade_at<kIndex>()...}};
}

constexpr auto kShades = make_shades(std::make_index_sequence<kShadeCount>{});

const Shade& shade_of(std::int64_t seconds) {
  const auto step =
      static_cast<std::size_t>(std::max<std::int64_t>(seconds, 0) / kShadeStep);
  return kShades[std::min(step, kShades.size() - 1)];
}

// The weight of a line's kind, over its shade's colors: a step's header in
// bold, an error bold and underlined, a warning underlined (their red and
// yellow would vanish on the red and yellow backgrounds).
struct KindLook {
  LineColor::Kind kind;
  std::array<Paint, 2> paints;
};

constexpr auto kKindLooks = std::to_array<KindLook>({
    {.kind = LineColor::Kind::kStep,
     .paints = {{&termcolor::bold<char>, nullptr}}},
    {.kind = LineColor::Kind::kError,
     .paints = {{&termcolor::bold<char>, &termcolor::underline<char>}}},
    {.kind = LineColor::Kind::kWarning,
     .paints = {{&termcolor::underline<char>, nullptr}}},
});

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

// How long a message took: +Ns under a minute, else +m:ss (+h:mm:ss).
std::string took_text(std::int64_t seconds) {
  return "+" + short_length(seconds);
}

// An hour of the day, in seconds, as HH:MM:SS.
std::string clock_text(std::int64_t seconds) {
  const std::int64_t day =
      ((seconds % kSecondsInDay) + kSecondsInDay) % kSecondsInDay;
  return std::format("{:02}:{:02}:{:02}", day / 3600, day % 3600 / 60,
                     day % 60);
}

// The hour now, in seconds of the day: an unstamped line's.
std::int64_t local_clock() {
  const std::time_t now = std::time(nullptr);
  std::tm parts{};
  localtime_r(&now, &parts);
  return (parts.tm_hour * std::int64_t{3600}) +
         (parts.tm_min * std::int64_t{60}) + parts.tm_sec;
}

// One of stdout's sizes (field of TIOCGWINSZ's answer), else the variable's
// number, else fallback.
std::size_t window_size(decltype(winsize::ws_col) winsize::* field,
                        const char* variable, std::size_t fallback) {
  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.*field > 0) {
    return size.*field;
  }
  if (const char* given = std::getenv(variable)) {
    std::size_t value = 0;
    const std::string_view text(given);
    if (std::from_chars(text.data(), text.data() + text.size(), value).ec ==
            std::errc() &&
        value > 0) {
      return value;
    }
  }
  return fallback;
}

}  // namespace

BuildView::BuildView(Size width, bool colored, Size height)
    : width_(std::move(width)), colored_(colored), height_(std::move(height)) {}

std::size_t BuildView::terminal_width() {
  return window_size(&winsize::ws_col, "COLUMNS", 80);
}

std::size_t BuildView::terminal_height() {
  return window_size(&winsize::ws_row, "LINES", 24);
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

std::size_t BuildView::rows(std::string_view text, std::size_t columns) {
  // A text that fills its last row to the edge gets a space from paint():
  // terminals differ on where the cursor stands then (some wrap at once),
  // and one column more starts a new row on all of them. So a row more
  // than the whole rows, always.
  return (columns_of(text) / std::max<std::size_t>(columns, 1)) + 1;
}

BuildView::Rgb BuildView::heat(std::int64_t seconds) {
  return heat_of(seconds);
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

void BuildView::keep(Shown shown) {
  shown_.push_back(std::move(shown));
  while (shown_.size() > kKeptEntries) shown_.pop_front();
}

std::size_t BuildView::end_open(std::int64_t at, std::int64_t clock) {
  if (!open_) return 0;
  const std::int64_t took = std::max<std::int64_t>(0, at - open_->at);
  const std::int64_t build = std::max(at, open_->at);
  keep(Done{.message = *std::move(open_),
            .took = took,
            .build = build,
            .end_clock = clock});
  open_.reset();
  const std::size_t added = 1 + blanks_;
  for (; blanks_ > 0; --blanks_) keep(Blank{});
  return added;
}

std::size_t BuildView::take(std::string_view raw) {
  std::string_view body = raw;
  while (body.ends_with('\n')) body.remove_suffix(1);
  if (body.empty()) {
    // A step's end: under the open message, once that one ends.
    if (open_) {
      ++blanks_;
      return 0;
    }
    keep(Blank{});
    return 1;
  }
  const std::optional<LineColor::Stamp> stamp = LineColor::split(body);
  const std::string_view text = stamp ? stamp->text : body;
  std::int64_t at = elapsed_;
  if (stamp) {
    at = seconds_of(stamp->run).value_or(elapsed_);
    account(at);
    elapsed_ = std::max(elapsed_, at);
  }
  const std::int64_t clock =
      stamp ? (stamp->hours * 3600) + (stamp->minutes * 60) + stamp->seconds
            : local_clock();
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
  // The message before ends as this one begins.
  const std::size_t added = end_open(at, clock);
  open_ = Message{.number = ++messages_,
                  .phase = phase_,
                  .text = cut(text, std::numeric_limits<std::size_t>::max()),
                  .kind = kind,
                  .clock = clock,
                  .at = at};
  return added;
}

std::string BuildView::open_text(const Message& message,
                                 std::string_view mark) {
  return std::format("#{} {}: {} {} {}", message.number, message.phase,
                     message.text, clock_text(message.clock), mark);
}

std::string BuildView::text_of(const Done& done) {
  const Message& message = done.message;
  return std::format("#{} {}: {} {} {} {} {};", message.number, message.phase,
                     message.text, clock_text(message.clock),
                     clock_text(done.end_clock), took_text(done.took),
                     LineColor::length(done.build));
}

std::string BuildView::text_of(const Blank& /*blank*/) { return {}; }

std::size_t BuildView::paint(std::ostream& out, std::string text,
                             LineColor::Kind kind, std::int64_t seconds,
                             std::size_t width) const {
  const std::size_t taken = rows(text, width);
  // The space rows() counts on (a row filled to the edge).
  if (columns_of(text) % width == 0) text += ' ';
  if (colored_) {
    const Shade& shade = shade_of(seconds);
    out << shade.background << shade.foreground;
    if (const auto look = std::ranges::find(kKindLooks, kind, &KindLook::kind);
        look != kKindLooks.end()) {
      for (const Paint extra : look->paints) {
        if (extra != nullptr) out << extra;
      }
    }
    // The colors end before the newline: a terminal that scrolls fills the
    // new row with the background in use.
    out << text << termcolor::reset;
  } else {
    out << text;
  }
  out << '\n';
  return taken;
}

void BuildView::put(std::ostream& out, const Done& done,
                    std::size_t width) const {
  paint(out, text_of(done), done.message.kind, done.took, width);
}

void BuildView::put(std::ostream& out, const Blank& /*blank*/,
                    std::size_t /*width*/) const {
  out << '\n';
}

void BuildView::take_live(std::ostream& out) {
  if (!floor_shown_ && open_rows_ == 0) return;
  // From the floor's row (or the one under the open message) up to where
  // the open message begins, and everything from there on erased.
  out << '\r';
  if (open_rows_ > 0) out << std::format("\x1b[{}A", open_rows_);
  out << kEraseBelow;
  floor_shown_ = false;
  open_rows_ = 0;
}

void BuildView::put_live(std::ostream& out, std::size_t width) {
  if (open_) {
    const std::int64_t running =
        std::max<std::int64_t>(0, elapsed_ - open_->at);
    open_rows_ = paint(
        out, open_text(*open_, kSpinnerFrames[frame_ % kSpinnerFrames.size()]),
        open_->kind, running, width);
  }
  if (colored_) {
    out << termcolor::reverse << floor(elapsed_) << termcolor::reset;
  } else {
    out << floor(elapsed_);
  }
  floor_shown_ = true;
  drawn_width_ = width;
  out.flush();
}

void BuildView::repaint(std::ostream& out, std::size_t width) {
  out << kHome << kEraseBelow;
  floor_shown_ = false;
  open_rows_ = 0;
  // The screen's rows less the floor's and the open message's: as many of
  // the last entries as fit there.
  std::size_t room = std::max<std::size_t>(height_(), 2) - 1;
  if (open_) {
    room -= std::min(room, rows(open_text(*open_, kSpinnerFrames[0]), width));
  }
  std::size_t first = shown_.size();
  for (std::size_t used = 0; first > 0; --first) {
    const std::size_t need =
        rows(std::visit([](const auto& it) { return text_of(it); },
                        shown_[first - 1]),
             width);
    if (used + need > room) break;
    used += need;
  }
  for (std::size_t at = first; at < shown_.size(); ++at) {
    std::visit([&](const auto& it) { put(out, it, width); }, shown_[at]);
  }
  put_live(out, width);
}

std::size_t BuildView::refit(std::ostream& out) {
  const std::size_t width = std::max<std::size_t>(width_(), 2);
  // A pinch in Termux, Ctrl and the wheel on a PC: the font's size, so the
  // columns, changed since the screen was drawn (the user, 2026-12-09:
  // "quando afastar ele refaz as linhas", "mesma coisa com ctrl scowl up").
  if (drawn_width_ != 0 && width != drawn_width_) repaint(out, width);
  return width;
}

void BuildView::line(std::ostream& out, std::string_view raw) {
  const std::size_t width = refit(out);
  take_live(out);
  const std::size_t added = std::min(take(raw), shown_.size());
  for (std::size_t at = shown_.size() - added; at < shown_.size(); ++at) {
    std::visit([&](const auto& it) { put(out, it, width); }, shown_[at]);
  }
  put_live(out, width);
}

void BuildView::tick(std::ostream& out, std::int64_t elapsed) {
  elapsed_ = std::max(elapsed_, elapsed);
  ++frame_;
  const std::size_t width = refit(out);
  take_live(out);
  put_live(out, width);
}

void BuildView::clear(std::ostream& out) {
  take_live(out);
  out.flush();
}

void BuildView::leave(std::ostream& out) {
  const std::size_t width = refit(out);
  take_live(out);
  if (open_) {
    paint(out, open_text(*open_, "…"), open_->kind,
          std::max<std::int64_t>(0, elapsed_ - open_->at), width);
  }
  out.flush();
}

void BuildView::finish(std::ostream& out, std::int64_t total) {
  const std::size_t width = refit(out);
  elapsed_ = std::max(elapsed_, total);
  account(elapsed_);
  take_live(out);
  std::size_t added = 0;
  if (open_) {
    // The last message ends with the run: its hour then is its own and the
    // time it took.
    const std::int64_t took = std::max<std::int64_t>(0, elapsed_ - open_->at);
    added = std::min(end_open(elapsed_, open_->clock + took), shown_.size());
  }
  for (std::size_t at = shown_.size() - added; at < shown_.size(); ++at) {
    std::visit([&](const auto& it) { put(out, it, width); }, shown_[at]);
  }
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
