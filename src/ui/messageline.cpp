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

// termcolor's named colors for the Palette's.
struct NamedPaint {
  Named named;
  Paint paint;
};

constexpr auto kNamedPaints = std::to_array<NamedPaint>({
    {.named = Named::kRed, .paint = &termcolor::red<char>},
    {.named = Named::kGreen, .paint = &termcolor::green<char>},
    {.named = Named::kYellow, .paint = &termcolor::yellow<char>},
    {.named = Named::kBlue, .paint = &termcolor::blue<char>},
    {.named = Named::kMagenta, .paint = &termcolor::magenta<char>},
    {.named = Named::kCyan, .paint = &termcolor::cyan<char>},
    {.named = Named::kBrightBlue, .paint = &termcolor::bright_blue<char>},
    {.named = Named::kBrightCyan, .paint = &termcolor::bright_cyan<char>},
});

// named's paint; nullptr for the terminal's own color.
constexpr Paint paint_of(Named named) {
  const auto found = std::ranges::find(kNamedPaints, named, &NamedPaint::named);
  return found == kNamedPaints.end() ? nullptr : found->paint;
}

// The three palettes of the parts: on the terminal's own background, on a
// dark shade, on a light one.
constexpr std::size_t kOnTerminal = 0;
constexpr std::size_t kOnDark = 1;
constexpr std::size_t kOnLight = 2;

// A part's paints in the three palettes, from the Palette's tones: the
// 24-bit ones instantiated from its constants (kInk).
struct PartPaints {
  LinePart part;
  std::array<Paint, 3> tones;
};

template <std::size_t kIndex>
constexpr PartPaints part_paints() {
  constexpr PartTones kTones = Palette::kParts[kIndex];
  return {.part = kTones.part,
          .tones = {
              {paint_of(kTones.on_terminal),
               kInk<kTones.on_dark.r, kTones.on_dark.g, kTones.on_dark.b>,
               kInk<kTones.on_light.r, kTones.on_light.g, kTones.on_light.b>}}};
}

template <std::size_t... kIndex>
constexpr std::array<PartPaints, sizeof...(kIndex)> make_part_paints(
    std::index_sequence<kIndex...> /*indices*/) {
  return {{part_paints<kIndex>()...}};
}

constexpr auto kPartPaints =
    make_part_paints(std::make_index_sequence<Palette::kParts.size()>{});

// A shade's background, and which palette reads on it.
struct Shade {
  Paint background;
  std::size_t tone;
};

// The gradient as a table of shades made when maestro compiles: one each
// kShadeStep seconds, from the first stop to the last.
constexpr std::size_t kShadeCount =
    static_cast<std::size_t>(
        (Palette::kHeatStops.back().from - Palette::kPlainUnder) /
        TermLook::kShadeStep) +
    1;

template <std::size_t kIndex>
constexpr Shade shade_at() {
  constexpr Rgb kRgb = Palette::heat_at(
      Palette::kPlainUnder +
      (static_cast<std::int64_t>(kIndex) * TermLook::kShadeStep));
  return {.background = kPaper<kRgb.r, kRgb.g, kRgb.b>,
          .tone = Palette::light(kRgb) ? kOnLight : kOnDark};
}

template <std::size_t... kIndex>
constexpr std::array<Shade, sizeof...(kIndex)> make_shades(
    std::index_sequence<kIndex...> /*indices*/) {
  return {{shade_at<kIndex>()...}};
}

constexpr auto kShades = make_shades(std::make_index_sequence<kShadeCount>{});

// The shade of a line that took seconds; nullptr under a minute.
const Shade* shade_of(std::int64_t seconds) {
  if (seconds < Palette::kPlainUnder) return nullptr;
  const auto step = static_cast<std::size_t>((seconds - Palette::kPlainUnder) /
                                             TermLook::kShadeStep);
  return &kShades[std::min(step, kShades.size() - 1)];
}

// A weight's paints, in the order termcolor writes them: bold, underline,
// the color.
void put_weight(std::ostream& out, const Weight& weight) {
  if (weight.bold) out << termcolor::bold;
  if (weight.underline) out << termcolor::underline;
  if (const Paint color = paint_of(weight.color)) out << color;
}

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

std::vector<LineRow> LineLayout::split(const LinePieces& pieces,
                                       std::size_t columns) {
  const std::vector<std::string> rows = wrap(joined(pieces), columns);
  std::vector<LineRow> split(rows.size());
  // Where the rows are in the pieces: a piece can go on in the next row.
  std::size_t piece = 0;
  std::size_t inside = 0;
  for (std::size_t row = 0; row < rows.size(); ++row) {
    split[row].indented = row > 0;
    std::size_t rest = rows[row].size();
    while (rest > 0 && piece < pieces.size()) {
      const std::string& text = pieces[piece].text;
      if (inside == text.size()) {
        ++piece;
        inside = 0;
        continue;
      }
      const std::size_t taken = std::min(rest, text.size() - inside);
      split[row].pieces.push_back(
          {.part = pieces[piece].part, .text = text.substr(inside, taken)});
      rest -= taken;
      inside += taken;
    }
  }
  return split;
}

void TermLook::put(std::ostream& out, LinePart part, LineColor::Kind kind,
                   std::int64_t seconds) {
  const Shade* shade = shade_of(seconds);
  const std::size_t tone = shade == nullptr ? kOnTerminal : shade->tone;
  if (shade != nullptr) out << shade->background;
  if (const auto look = std::ranges::find(kPartPaints, part, &PartPaints::part);
      look != kPartPaints.end() && look->tones[tone] != nullptr) {
    out << look->tones[tone];
  }
  if (part == LinePart::kText) put_weight(out, weight(kind, shade != nullptr));
}

void TermLook::end(std::ostream& out) { out << termcolor::reset; }

}  // namespace maestro
