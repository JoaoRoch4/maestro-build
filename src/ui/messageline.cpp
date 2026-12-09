// SPDX-License-Identifier: BSD-3-Clause

#include "messageline.h"

#include <PCH.h>

namespace maestro {

namespace {

// One UTF-8 character's bytes, from its first.
std::size_t char_bytes(unsigned char first) {
  if (first < 0x80) return 1;
  if ((first >> 5) == 0x6) return 2;
  if ((first >> 4) == 0xE) return 3;
  if ((first >> 3) == 0x1E) return 4;
  return 1;
}

// The background by how long a line took: each stop's color at its
// second, and between two stops a mix of both. Under the first stop, a
// minute, the terminal's own background: most lines take less, and the
// screen was all green ("neon de vomito", the user, 2026-12-09).
struct HeatStop {
  std::int64_t from;
  TermLook::Rgb rgb;
};

constexpr auto kHeatStops = std::to_array<HeatStop>({
    {.from = 60, .rgb = {.r = 58, .g = 102, .b = 72}},    // a soft green
    {.from = 180, .rgb = {.r = 214, .g = 150, .b = 30}},  // amber
    {.from = 300, .rgb = {.r = 94, .g = 18, .b = 36}},    // dark wine
    {.from = 900, .rgb = {.r = 255, .g = 0, .b = 0}},     // red 255
});

// Under it, no background.
constexpr std::int64_t kPlainUnder = kHeatStops.front().from;

constexpr TermLook::Rgb heat_of(std::int64_t seconds) {
  const std::int64_t at = std::max(seconds, kPlainUnder);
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

// The three palettes of the parts: on the terminal's own background, on a
// dark shade, on a light one.
constexpr std::size_t kOnTerminal = 0;
constexpr std::size_t kOnDark = 1;
constexpr std::size_t kOnLight = 2;

// A shade's background, and which palette reads on it.
struct Shade {
  Paint background;
  std::size_t tone;
};

// Whether black reads better than white on rgb: its brightness as the eye
// weighs the three (ITU-R BT.601), out of 255.
constexpr bool light_rgb(TermLook::Rgb rgb) {
  return ((299 * rgb.r) + (587 * rgb.g) + (114 * rgb.b)) / 1000 >= 140;
}

// termcolor's 24-bit colors are templates (the color is in the escape the
// function writes), so the gradient is a table of shades made when maestro
// compiles: one each kShadeStep seconds, from the first stop to the last.
constexpr std::int64_t kShadeStep = 15;
constexpr std::size_t kShadeCount =
    static_cast<std::size_t>((kHeatStops.back().from - kPlainUnder) /
                             kShadeStep) +
    1;

template <std::size_t kIndex>
constexpr Shade shade_at() {
  constexpr TermLook::Rgb kRgb =
      heat_of(kPlainUnder + (static_cast<std::int64_t>(kIndex) * kShadeStep));
  return {.background = kPaper<kRgb.r, kRgb.g, kRgb.b>,
          .tone = light_rgb(kRgb) ? kOnLight : kOnDark};
}

template <std::size_t... kIndex>
constexpr std::array<Shade, sizeof...(kIndex)> make_shades(
    std::index_sequence<kIndex...> /*indices*/) {
  return {{shade_at<kIndex>()...}};
}

constexpr auto kShades = make_shades(std::make_index_sequence<kShadeCount>{});

// The shade of a line that took seconds; nullptr under a minute.
const Shade* shade_of(std::int64_t seconds) {
  if (seconds < kPlainUnder) return nullptr;
  const auto step =
      static_cast<std::size_t>((seconds - kPlainUnder) / kShadeStep);
  return &kShades[std::min(step, kShades.size() - 1)];
}

// Each part's color in the three palettes ("deixa cada topico da linha com
// uma cor nao tudo branco", the user, 2026-12-09). On the terminal's
// background, termcolor's named colors (the terminal's theme picks them);
// on the shades, 24-bit ones ("e que aceita true color rgb tambem"): light
// on the dark shades, dark on the amber. The text's color on the terminal
// is its kind's (kPlainKinds).
struct PartLook {
  LinePart part;
  std::array<Paint, 3> tones;
};

constexpr auto kPartLooks = std::to_array<PartLook>({
    {.part = LinePart::kNumber,
     .tones = {{&termcolor::magenta<char>, kInk<215, 215, 215>,
                kInk<70, 0, 70>}}},
    {.part = LinePart::kPhase,
     .tones = {{&termcolor::cyan<char>, kInk<140, 230, 255>,
                kInk<0, 70, 100>}}},
    {.part = LinePart::kText,
     .tones = {{nullptr, kInk<255, 255, 255>, kInk<0, 0, 0>}}},
    {.part = LinePart::kHour,
     .tones = {{&termcolor::bright_blue<char>, kInk<185, 210, 255>,
                kInk<0, 40, 130>}}},
    {.part = LinePart::kTook,
     .tones = {{&termcolor::yellow<char>, kInk<255, 230, 120>,
                kInk<100, 45, 0>}}},
    {.part = LinePart::kBuild,
     .tones = {{&termcolor::green<char>, kInk<170, 255, 170>, kInk<0, 80, 0>}}},
    {.part = LinePart::kMark,
     .tones = {{&termcolor::bright_cyan<char>, kInk<255, 255, 255>,
                kInk<0, 0, 0>}}},
});

// The look of a line's kind, on its text.
struct KindLook {
  LineColor::Kind kind;
  std::array<Paint, 2> paints;
};

// On a shade, a weight: a step's header in bold, an error bold and
// underlined, a warning underlined (their red and yellow would vanish on
// the amber and red backgrounds).
constexpr auto kShadedKinds = std::to_array<KindLook>({
    {.kind = LineColor::Kind::kStep,
     .paints = {{&termcolor::bold<char>, nullptr}}},
    {.kind = LineColor::Kind::kError,
     .paints = {{&termcolor::bold<char>, &termcolor::underline<char>}}},
    {.kind = LineColor::Kind::kWarning,
     .paints = {{&termcolor::underline<char>, nullptr}}},
});

// On the terminal's own background, the colors the lines had before
// (LineColor's), the step's header bold in the terminal's own color (the
// phase before it is cyan).
constexpr auto kPlainKinds = std::to_array<KindLook>({
    {.kind = LineColor::Kind::kStep,
     .paints = {{&termcolor::bold<char>, nullptr}}},
    {.kind = LineColor::Kind::kDone,
     .paints = {{&termcolor::green<char>, nullptr}}},
    {.kind = LineColor::Kind::kError,
     .paints = {{&termcolor::bold<char>, &termcolor::red<char>}}},
    {.kind = LineColor::Kind::kWarning,
     .paints = {{&termcolor::yellow<char>, nullptr}}},
});

}  // namespace

std::string_view LineLayout::indent(std::size_t columns) {
  // Room for the indent and a few characters after it, or none.
  return columns > (kIndent.size() * 2) + 1 ? kIndent : std::string_view();
}

std::vector<std::string> LineLayout::wrap(std::string_view text,
                                          std::size_t columns) {
  const std::size_t first = std::max<std::size_t>(columns, 2) - 1;
  const std::size_t rest = first - indent(columns).size();
  std::vector<std::string> lines(1);
  std::size_t used = 0;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t length = std::min(
        char_bytes(static_cast<unsigned char>(text[at])), text.size() - at);
    if (used == (lines.size() == 1 ? first : rest)) {
      lines.emplace_back();
      used = 0;
    }
    lines.back().append(text.substr(at, length));
    ++used;
    at += length;
  }
  return lines;
}

std::size_t LineLayout::rows(std::string_view text, std::size_t columns) {
  return wrap(text, columns).size();
}

std::string LineLayout::joined(const LinePieces& pieces) {
  std::string whole;
  for (const LinePiece& piece : pieces) whole += piece.text;
  return whole;
}

std::optional<TermLook::Rgb> TermLook::heat(std::int64_t seconds) {
  if (seconds < kPlainUnder) return std::nullopt;
  return heat_of(seconds);
}

void TermLook::put(std::ostream& out, LinePart part, LineColor::Kind kind,
                   std::int64_t seconds) {
  const Shade* shade = shade_of(seconds);
  const std::size_t tone = shade == nullptr ? kOnTerminal : shade->tone;
  if (shade != nullptr) out << shade->background;
  if (const auto look = std::ranges::find(kPartLooks, part, &PartLook::part);
      look != kPartLooks.end() && look->tones[tone] != nullptr) {
    out << look->tones[tone];
  }
  if (part != LinePart::kText) return;
  const std::span<const KindLook> kinds =
      shade != nullptr ? std::span<const KindLook>(kShadedKinds)
                       : std::span<const KindLook>(kPlainKinds);
  if (const auto look = std::ranges::find(kinds, kind, &KindLook::kind);
      look != kinds.end()) {
    for (const Paint extra : look->paints) {
      if (extra != nullptr) out << extra;
    }
  }
}

void TermLook::end(std::ostream& out) { out << termcolor::reset; }

}  // namespace maestro
