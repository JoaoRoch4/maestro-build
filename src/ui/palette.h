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

/** A color as a terminal's 24-bit escapes and FTXUI's Color::RGB take it. */
struct Rgb {
  std::uint8_t r = 0; /**< Red. */
  std::uint8_t g = 0; /**< Green. */
  std::uint8_t b = 0; /**< Blue. */
  bool operator==(const Rgb&) const = default;
};

/**
 * One of the sixteen colors a terminal names; its theme says what they
 * look like, so they suit its background.
 */
enum class Named : std::uint8_t {
  kDefault, /**< The terminal's own text color. */
  kRed,
  kGreen,
  kYellow,
  kBlue,
  kMagenta,
  kCyan,
  kBrightBlue,
  kBrightCyan,
};

/**
 * A part's color in the three palettes: on the terminal's own background
 * (a named color, the theme's), on a dark shade and on a light one
 * (24-bit colors that read on them).
 */
struct PartTones {
  LinePart part = LinePart::kSpace;
  Named on_terminal = Named::kDefault;
  Rgb on_dark;
  Rgb on_light;
};

/** How a line's kind weighs its text: bold, underlined, a color. */
struct Weight {
  bool bold = false;
  bool underline = false;
  Named color = Named::kDefault;
  bool operator==(const Weight&) const = default;
};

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
struct NamedRgb {
  Named named = Named::kDefault;
  Rgb rgb;
};

/**
 * The interface's colors, all 24-bit (the user, 2026-12-10: "faz umas
 * cores distinguindo a interface, tipo como o Emacs faz", "com um tema
 * escuro parecido com o Vulkan Ashes", "umas cor meio neon, retrô", "e
 * deixa o fundo do jeito que o Termux usa"). The terminal's background stays;
 * each part of the interface is a face of its own, as in Emacs: the bars and
 * buttons on the Vulkanic Ashes greys and Vulkan tones (OwlView's palette,
 * `src/presentation/style/colors.cpp`), what has the keys in neon.
 */
struct UiTones {
  Rgb frame_focused;     /**< The border of the window with the keys. */
  Rgb frame_idle;        /**< The other windows' borders. */
  Rgb title;             /**< A window's title. */
  Rgb title_back;        /**< A window's title, when it has the keys. */
  Rgb button_text;       /**< A button's label. */
  Rgb button_back;       /**< A button. */
  Rgb button_focus;      /**< The button the keys are on: its background. */
  Rgb button_focus_text; /**< The button the keys are on: its label. */
  Rgb button_on;         /**< A button that is on (Lock, following the end). */
  Rgb button_on_text;    /**< A button that is on: its label. */
  Rgb menu_text;         /**< A menu's item. */
  Rgb menu_back;         /**< A menu's item: its bar. */
  Rgb menu_pick;         /**< The item the keys are on: its label. */
  Rgb menu_pick_back;    /**< The item the keys are on: its bar. */
  Rgb tab_text;          /**< A tab's title, not the open one. */
  Rgb tab_open;          /**< The open tab's title. */
  Rgb tab_keyed;         /**< The open tab's title, when it has the keys. */
  Rgb tab_keyed_back;    /**< ...and its background. */
  Rgb floor_text;        /**< The floor's text (the mode line). */
  Rgb floor_back;        /**< The floor's background. */
  Rgb key;               /**< A key in the status line (the echo area). */
  Rgb hint;              /**< Hints and the status line's words. */
  Rgb rule;              /**< The lines between the parts. */
};

/** From when a line's background is a color, and which. */
struct HeatStop {
  std::int64_t from = 0;
  Rgb rgb;
};

/**
 * maestro's colors as data, once (the user, 2026-12-09: "hoje a gente já
 * criou uma classe que faz o texto ser colorido aí a gente já pode criar
 * outra que faz a interface ser colorida também e isso tudo dentro de uma
 * hierarquia"). The looks derive from it and put the same colors on their
 * medium: TermLook on a terminal's stream (termcolor), ScreenLook on
 * FTXUI's screen, PlainLook nowhere. A color changed here changes on both.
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
  /** The background's stops, by the seconds a line took. */
  static constexpr auto kHeatStops = std::to_array<HeatStop>({
      {.from = 60, .rgb = {.r = 58, .g = 102, .b = 72}},    // a soft green
      {.from = 180, .rgb = {.r = 214, .g = 150, .b = 30}},  // amber
      {.from = 300, .rgb = {.r = 94, .g = 18, .b = 36}},    // dark wine
      {.from = 900, .rgb = {.r = 255, .g = 0, .b = 0}},     // red 255
  });

  /**
   * The named colors' 24-bit values (the user, 2026-12-09: "e use
   * truecolor de 24 bits rgb"): a window draws these, not the terminal's
   * theme; kDefault has none, the terminal's text color stays.
   */
  static constexpr auto kNamedRgb = std::to_array<NamedRgb>({
      {.named = Named::kRed, .rgb = {.r = 240, .g = 80, .b = 80}},
      {.named = Named::kGreen, .rgb = {.r = 110, .g = 210, .b = 120}},
      {.named = Named::kYellow, .rgb = {.r = 235, .g = 200, .b = 90}},
      {.named = Named::kBlue, .rgb = {.r = 90, .g = 140, .b = 235}},
      {.named = Named::kMagenta, .rgb = {.r = 210, .g = 120, .b = 225}},
      {.named = Named::kCyan, .rgb = {.r = 90, .g = 205, .b = 225}},
      {.named = Named::kBrightBlue, .rgb = {.r = 140, .g = 175, .b = 255}},
      {.named = Named::kBrightCyan, .rgb = {.r = 140, .g = 235, .b = 255}},
  });

  /**
   * The interface's tones: the Ashes greys (ash-300 #252525, ash-400
   * #313131, ash-600 #4a4a4a, the dim text #9a9a9a and #bbbbbb), the Vulkan
   * tones (navy #1d2d46, deep #2d3b6a, indigo #384589, plum #47366d,
   * violet #5a4485, mist #dde2f4) and the retro neon (cyan #05d9e8, pink
   * #ff2a6d, violet #b967ff, yellow #fffb96).
   */
  static constexpr UiTones kUi{
      .frame_focused = {.r = 0x05, .g = 0xd9, .b = 0xe8},
      .frame_idle = {.r = 0x4a, .g = 0x4a, .b = 0x4a},
      .title = {.r = 0xff, .g = 0x2a, .b = 0x6d},
      .title_back = {.r = 0x2d, .g = 0x3b, .b = 0x6a},
      .button_text = {.r = 0xdd, .g = 0xe2, .b = 0xf4},
      .button_back = {.r = 0x31, .g = 0x31, .b = 0x31},
      .button_focus = {.r = 0x38, .g = 0x45, .b = 0x89},
      .button_focus_text = {.r = 0x05, .g = 0xd9, .b = 0xe8},
      .button_on = {.r = 0x47, .g = 0x36, .b = 0x6d},
      .button_on_text = {.r = 0xff, .g = 0x2a, .b = 0x6d},
      .menu_text = {.r = 0xbb, .g = 0xbb, .b = 0xbb},
      .menu_back = {.r = 0x25, .g = 0x25, .b = 0x25},
      .menu_pick = {.r = 0x05, .g = 0xd9, .b = 0xe8},
      .menu_pick_back = {.r = 0x2d, .g = 0x3b, .b = 0x6a},
      .tab_text = {.r = 0x9a, .g = 0x9a, .b = 0x9a},
      .tab_open = {.r = 0xff, .g = 0x2a, .b = 0x6d},
      .tab_keyed = {.r = 0xff, .g = 0xff, .b = 0xff},
      .tab_keyed_back = {.r = 0x5a, .g = 0x44, .b = 0x85},
      .floor_text = {.r = 0xdd, .g = 0xe2, .b = 0xf4},
      .floor_back = {.r = 0x1d, .g = 0x2d, .b = 0x46},
      .key = {.r = 0xb9, .g = 0x67, .b = 0xff},
      .hint = {.r = 0x9a, .g = 0x9a, .b = 0x9a},
      .rule = {.r = 0x3e, .g = 0x3e, .b = 0x3e},
  };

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

  /** The background of a line that took seconds; none under a minute. */
  static constexpr std::optional<Rgb> heat(std::int64_t seconds) {
    if (seconds < kPlainUnder) return std::nullopt;
    return heat_at(seconds);
  }

  /**
   * Whether black reads better than white on rgb: its brightness as the eye
   * weighs the three (ITU-R BT.601), out of 255.
   */
  static constexpr bool light(Rgb rgb) {
    return ((299 * rgb.r) + (587 * rgb.g) + (114 * rgb.b)) / 1000 >= 140;
  }

  /** part's colors; nullptr for a part without any (the spaces). */
  static constexpr const PartTones* tones(LinePart part) {
    const auto found = std::ranges::find(kParts, part, &PartTones::part);
    return found == kParts.end() ? nullptr : &*found;
  }

  /** named's 24-bit value; nullopt for the terminal's own (kDefault). */
  static constexpr std::optional<Rgb> rgb_of(Named named) {
    const auto found = std::ranges::find(kNamedRgb, named, &NamedRgb::named);
    if (found == kNamedRgb.end()) return std::nullopt;
    return found->rgb;
  }

  /** kind's weight on its text, on a shade or not. */
  static constexpr Weight weight(LineColor::Kind kind, bool shaded) {
    const auto found = std::ranges::find(kKinds, kind, &KindTones::kind);
    if (found == kKinds.end()) return {};
    return shaded ? found->shaded : found->plain;
  }
};

}  // namespace maestro

#endif  // MAESTRO_PALETTE_H
