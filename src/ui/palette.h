// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_PALETTE_H
#define MAESTRO_PALETTE_H

#include <PCH.h>

#include "linecolor.h"
#include "maestrobase.h"

namespace maestro {

/**
 * The parts of a message's line, each in a color of its own (the user,
 * 2026-12-09: "deixa cada topico da linha com uma cor nao tudo branco",
 * "senao cansa olhar").
 */
enum class LinePart {
  kSpace,  /**< Between the others. */
  kNumber, /**< `#12`. */
  kPhase,  /**< `vcpkg:`, what the build is doing. */
  kText,   /**< What the log's line says, in its kind's look. */
  kHour,   /**< When it began or ended, its date before it when shown. */
  kTook,   /**< How long it took, or has been running. */
  kBuild,  /**< The run's time when it ended, and the semicolon. */
  kMark,   /**< The spinner's frame, or `…`. */
};

// The colors themselves live in owl-stl's owl::term::print::color since
// 2026-12-12 (the user: "coloca em owl::term::ui e term::print", "e
// ::print::color"): their names stay maestro's, as aliases.

/** A color as a terminal's 24-bit escapes and FTXUI's Color::RGB take it. */
using Rgb = owl::term::print::color::Rgb;

/** One of the sixteen colors a terminal names. */
using Named = owl::term::print::color::Named;

/** A part's color in the three palettes (owl::term::print::color). */
using PartTones = owl::term::print::color::PartTones<LinePart>;

/** How a line's kind weighs its text: bold, underlined, a color. */
using Weight = owl::term::print::color::Weight;

/**
 * A line's kind on its text: on the terminal's own background, the colors
 * the lines had before (LineColor's); on a shade, a weight only (red and
 * yellow would vanish on the amber and red backgrounds).
 */
struct KindTones {
  LineColor::Kind kind = LineColor::Kind::kPlain;
  Weight plain;
  Weight shaded;
};

/** A named color's 24-bit value, for a screen that draws only those. */
using NamedRgb = owl::term::print::color::NamedRgb;

/** The interface's colors (owl::term::print::color::Theme). */
using UiTones = owl::term::print::color::Theme;

/** From when a line's background is a color, and which. */
using HeatStop = owl::term::print::color::GradientStop;

/**
 * maestro's colors as data, once (the user, 2026-12-09: "hoje a gente já
 * criou uma classe que faz o texto ser colorido aí a gente já pode criar
 * outra que faz a interface ser colorida também e isso tudo dentro de uma
 * hierarquia"). The looks derive from it and put the same colors on their
 * medium: TermLook on a terminal's stream (termcolor), ScreenLook on
 * FTXUI's screen, PlainLook nowhere. A color changed here changes on both.
 * The colors and the gradient are owl-stl's (owl::term::print::color) since
 * 2026-12-12; maestro's own are its line's parts (kParts) and kinds (kKinds).
 *
 * From a minute on, a line's background says how long it took (heat()): a
 * soft green, amber at three minutes, dark wine at five, lighter to red 255
 * at fifteen and after (the user, 2026-12-09: "De cor de fundo verde
 * ameralo de até vinho escuro +5m dependo do tempo +15m vermelho 255", "o
 * fundo verde é quando passa de 1m antes é fundo do terminal senao fica
 * tudo verde", "e bota um verde mais suave").
 */
class Palette : public MaestroBase {
 public:
  /** The background's stops, by the seconds a line took (owl's kHeat). */
  static constexpr auto kHeatStops = owl::term::print::color::kHeat;

  /**
   * The named colors' 24-bit values (owl's kNamedRgb): a window draws these,
   * not the terminal's theme; kDefault has none.
   */
  static constexpr auto kNamedRgb = owl::term::print::color::kNamedRgb;

  /**
   * The interface's tones: the theme picked now among owl's (kThemes;
   * owl/term/print/color/theme.h), Vulkanic Ashes by default. Its back is
   * the background under everything, the screens' and the lines' (the user,
   * 2026-12-12: "desenha o fundo tbm por deixar o do termux buga").
   */
  static const UiTones& ui() noexcept;

  /** Under it, the terminal's own background: most lines take less. */
  static constexpr std::int64_t kPlainUnder = kHeatStops.front().from;

  /** Each part's colors; the text's on the terminal is its kind's. */
  static constexpr auto kParts = std::to_array<PartTones>({
      {.part = LinePart::kNumber,
       .on_terminal = Named::kMagenta,
       .on_dark = {.r = 215, .g = 215, .b = 215},
       .on_light = {.r = 70, .g = 0, .b = 70}},
      {.part = LinePart::kPhase,
       .on_terminal = Named::kCyan,
       .on_dark = {.r = 140, .g = 230, .b = 255},
       .on_light = {.r = 0, .g = 70, .b = 100}},
      {.part = LinePart::kText,
       .on_terminal = Named::kDefault,
       .on_dark = {.r = 255, .g = 255, .b = 255},
       .on_light = {.r = 0, .g = 0, .b = 0}},
      {.part = LinePart::kHour,
       .on_terminal = Named::kBrightBlue,
       .on_dark = {.r = 185, .g = 210, .b = 255},
       .on_light = {.r = 0, .g = 40, .b = 130}},
      {.part = LinePart::kTook,
       .on_terminal = Named::kYellow,
       .on_dark = {.r = 255, .g = 230, .b = 120},
       .on_light = {.r = 100, .g = 45, .b = 0}},
      {.part = LinePart::kBuild,
       .on_terminal = Named::kGreen,
       .on_dark = {.r = 170, .g = 255, .b = 170},
       .on_light = {.r = 0, .g = 80, .b = 0}},
      {.part = LinePart::kMark,
       .on_terminal = Named::kBrightCyan,
       .on_dark = {.r = 255, .g = 255, .b = 255},
       .on_light = {.r = 0, .g = 0, .b = 0}},
  });

  /**
   * The kinds' weights: a step's header bold in the terminal's own color
   * (the phase before it is cyan), Done green, an error bold and red (bold
   * and underlined on a shade), a warning yellow (underlined on a shade).
   */
  static constexpr auto kKinds = std::to_array<KindTones>({
      {.kind = LineColor::Kind::kStep,
       .plain = {.bold = true},
       .shaded = {.bold = true}},
      {.kind = LineColor::Kind::kDone,
       .plain = {.color = Named::kGreen},
       .shaded = {}},
      {.kind = LineColor::Kind::kError,
       .plain = {.bold = true, .color = Named::kRed},
       .shaded = {.bold = true, .underline = true}},
      {.kind = LineColor::Kind::kWarning,
       .plain = {.color = Named::kYellow},
       .shaded = {.underline = true}},
  });

  /**
   * The background of a line that took seconds, a mix of the two stops
   * around it; under kPlainUnder, the first.
   */
  static constexpr Rgb heat_at(std::int64_t seconds) {
    return owl::term::print::color::gradient_at(kHeatStops, seconds);
  }

  /** The background of a line that took seconds; none under a minute. */
  static constexpr std::optional<Rgb> heat(std::int64_t seconds) {
    return owl::term::print::color::gradient(kHeatStops, seconds);
  }

  /**
   * Whether black reads better than white on rgb: its brightness as the eye
   * weighs the three (ITU-R BT.601), out of 255.
   */
  static constexpr bool light(Rgb rgb) {
    return owl::term::print::color::light(rgb);
  }

  /** part's colors; nullptr for a part without any (the spaces). */
  static constexpr const PartTones* tones(LinePart part) {
    const auto found = std::ranges::find(kParts, part, &PartTones::part);
    return found == kParts.end() ? nullptr : &*found;
  }

  /** named's 24-bit value; nullopt for the terminal's own (kDefault). */
  static constexpr std::optional<Rgb> rgb_of(Named named) {
    return owl::term::print::color::rgb_of(named);
  }

  /** kind's weight on its text, on a shade or not. */
  static constexpr Weight weight(LineColor::Kind kind, bool shaded) {
    const auto found = std::ranges::find(kKinds, kind, &KindTones::kind);
    if (found == kKinds.end()) return {};
    return shaded ? found->shaded : found->plain;
  }
};

/**
 * Which of owl's themes maestro draws in now: an index into kThemes (the
 * user, 2026-12-12: "faz essa lista e possa ser possivel mudar de tema em
 * runtime"). Any thread may ask.
 */
[[nodiscard]] std::size_t current_theme() noexcept;

/** Draws in the theme at index from now on; one past the list is 0. */
void choose_theme(std::size_t index) noexcept;

}  // namespace maestro

#endif  // MAESTRO_PALETTE_H
