// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MESSAGELINE_H
#define MAESTRO_MESSAGELINE_H

#include <PCH.h>

#include "linecolor.h"
#include "maestrobase.h"
#include "palette.h"

namespace maestro {

// The line's layout, its looks and the line itself are owl-stl's
// owl::term::print since 2026-12-12 (the user: "coloca em owl::term::ui e
// term::print", "os outros só vão usar os templates"): maestro's names stay,
// as aliases and thin layers, with maestro's parts (LinePart) and kinds
// (LineColor::Kind) as the templates' arguments.

/** A part of a line and its text. */
using LinePiece = owl::term::print::Piece<LinePart>;

/** A line, piece by piece. */
using LinePieces = owl::term::print::Pieces<LinePart>;

/** A row of a line on the terminal: its pieces, behind the indent or not. */
using LineRow = owl::term::print::Row<LinePart>;

/**
 * How a message's line takes the terminal's rows (owl's Layout; its indent
 * is the user's, 2026-12-09: "da um tab na quebra de linha sucessivamente").
 */
using LineLayout = owl::term::print::Layout;

/** A termcolor manipulator: a color or a weight written to a stream. */
using Paint = owl::term::print::color::Paint;

/**
 * A 24-bit color for the text, as a Paint, beside termcolor's sixteen named
 * ones (the user, 2026-12-09: "e que aceita true color rgb tambem"): made
 * when maestro compiles, so a constexpr table takes it.
 */
template <std::uint8_t kR, std::uint8_t kG, std::uint8_t kB>
inline constexpr Paint kInk = owl::term::print::color::kInk<kR, kG, kB>;

/** A 24-bit background, as a Paint. */
template <std::uint8_t kR, std::uint8_t kG, std::uint8_t kB>
inline constexpr Paint kPaper = owl::term::print::color::kPaper<kR, kG, kB>;

/**
 * maestro's Palette as owl::term::print::TermLook takes it (a TermPalette):
 * a line's parts are LinePart, its context the line's kind and how long it
 * took, the background's gradient the heat in steps of 15 seconds, and only
 * the text weighed by its kind.
 */
struct BuildPalette : Palette {
  /** A line's parts. */
  using Part = LinePart;

  /** What a line knows besides its parts. */
  struct Context {
    LineColor::Kind kind = LineColor::Kind::kPlain; /**< Its kind. */
    std::int64_t seconds = 0; /**< How long it took or has been running. */
  };

  /** The background's gradient: the heat. */
  static constexpr auto kShade = kHeatStops;

  /** The background's gradient comes in steps this long. */
  static constexpr std::int64_t kShadeStep = 15;

  /** How long a line took. */
  static constexpr std::int64_t seconds(const Context& context) {
    return context.seconds;
  }

  /** part's weight: the text's is its kind's; the others have none. */
  static constexpr Weight weight(LinePart part, const Context& context,
                                 bool shaded) {
    return part == LinePart::kText ? Palette::weight(context.kind, shaded)
                                   : Weight{};
  }
};

/**
 * What a look gives MessageLine: put() writes the colors of a part (of a
 * line of kind that took seconds) before its text, end() takes them away
 * after it.
 */
template <class Look>
concept LineLook = requires(std::ostream& out, LinePart part,
                            LineColor::Kind kind, std::int64_t seconds) {
  Look::put(out, part, kind, seconds);
  Look::end(out);
};

/** No colors: off a terminal, and the tests' screens. */
class PlainLook : public Palette {
 public:
  static void put(std::ostream& /*out*/, LinePart /*part*/,
                  LineColor::Kind /*kind*/, std::int64_t /*seconds*/) {}
  static void end(std::ostream& /*out*/) {}
};

/**
 * The Palette's colors on a terminal, by termcolor (the user, 2026-12-01:
 * "usa o termcolor para o script ser compatível com o Windows"): owl's
 * TermLook over BuildPalette. Under a minute the named colors, which follow
 * the terminal's theme; on a shade, the background by how long the line took
 * (heat()) and 24-bit colors that read on it, in steps of kShadeStep seconds.
 */
class TermLook : public Palette {
 public:
  /** A color, as the tests name it. */
  using Rgb = maestro::Rgb;

  /** The background's gradient comes in steps this long. */
  static constexpr std::int64_t kShadeStep = BuildPalette::kShadeStep;

  /** part's colors, of a line of kind that took seconds, out to out. */
  static void put(std::ostream& out, LinePart part, LineColor::Kind kind,
                  std::int64_t seconds);

  /** The colors taken away. */
  static void end(std::ostream& out);
};

/** A LineLook as owl's Line takes a look: the context split into its two. */
template <LineLook Look>
struct ContextLook {
  static void put(std::ostream& out, LinePart part,
                  const BuildPalette::Context& context) {
    Look::put(out, part, context.kind, context.seconds);
  }
  static void end(std::ostream& out) { Look::end(out); }
};

/**
 * A message's line drawn (the user, 2026-12-09: "cria um classe template
 * para desenhar a linha com todoas esas mudanças"): owl's Line, its pieces
 * in the rows LineLayout makes for the terminal's width, each in Look's
 * colors for its part, the line's kind and how long it took. Look is the
 * policy: TermLook on a terminal, PlainLook off one.
 */
template <LineLook Look>
class MessageLine : public MaestroBase {
 public:
  /** A line of kind that took (or has been running) seconds. */
  MessageLine(LinePieces pieces, LineColor::Kind kind, std::int64_t seconds)
      : line_(std::move(pieces), {.kind = kind, .seconds = seconds}) {}

  /** The line out to out on a terminal columns wide: its rows. */
  std::size_t draw(std::ostream& out, std::size_t columns) const {
    return line_.draw(out, columns);
  }

 private:
  owl::term::print::Line<LinePart, BuildPalette::Context, ContextLook<Look>>
      line_;
};

}  // namespace maestro

#endif  // MAESTRO_MESSAGELINE_H
