// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MESSAGELINE_H
#define MAESTRO_MESSAGELINE_H

#include <PCH.h>

#include "linecolor.h"
#include "maestrobase.h"
#include "palette.h"

namespace maestro {

/** A part of a line and its text. */
struct LinePiece {
  LinePart part = LinePart::kSpace;
  std::string text;
  bool operator==(const LinePiece&) const = default;
};

/** A line, piece by piece. */
using LinePieces = std::vector<LinePiece>;

/** A row of a line on the terminal: its pieces, behind the indent or not. */
struct LineRow {
  bool indented = false; /**< A row that goes on: LineLayout::indent(). */
  LinePieces pieces;     /**< Its pieces, none empty. */
  bool operator==(const LineRow&) const = default;
};

/** How a message's line takes the terminal's rows. */
class LineLayout : public MaestroBase {
 public:
  /**
   * What comes before each row of a message after its first (the user,
   * 2026-12-09: "da um tab na quebra de linha sucessivamente"), so a row
   * that goes on is never taken for a new message.
   */
  static constexpr std::string_view kIndent = "    ";

  /** kIndent on a terminal columns wide; none where it would leave no room. */
  static std::string_view indent(std::size_t columns);

  /**
   * text in rows for a terminal columns wide: one column short of the width
   * (a character in the last one makes some terminals wrap at once), the
   * rows after the first kIndent shorter; a UTF-8 character is never split.
   * An empty text is one row.
   */
  static std::vector<std::string> wrap(std::string_view text,
                                       std::size_t columns);

  /** How many rows wrap() makes of text. */
  static std::size_t rows(std::string_view text, std::size_t columns);

  /** The pieces' texts, one after another. */
  static std::string joined(const LinePieces& pieces);

  /**
   * pieces in wrap()'s rows: a piece that goes on in the next row is split
   * there. Both looks draw these: TermLook on the terminal, ScreenLook in a
   * window.
   */
  static std::vector<LineRow> split(const LinePieces& pieces,
                                    std::size_t columns);
};

/** A termcolor manipulator: a color or a weight written to a stream. */
using Paint = std::ostream& (*)(std::ostream&);

/**
 * A 24-bit color for the text, as a Paint, beside termcolor's sixteen named
 * ones (the user, 2026-12-09: "e que aceita true color rgb tambem"): made
 * when maestro compiles, so a constexpr table takes it.
 */
template <std::uint8_t kR, std::uint8_t kG, std::uint8_t kB>
inline constexpr Paint kInk = &termcolor::color<kR, kG, kB, char>;

/** A 24-bit background, as a Paint. */
template <std::uint8_t kR, std::uint8_t kG, std::uint8_t kB>
inline constexpr Paint kPaper = &termcolor::on_color<kR, kG, kB, char>;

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
 * "usa o termcolor para o script ser compatível com o Windows"): under a
 * minute the named colors, which follow the terminal's theme; on a shade,
 * the background by how long the line took (heat()) and 24-bit colors that
 * read on it. termcolor's 24-bit colors are templates (the color is in the
 * escape the function writes), so they come from the Palette's constants
 * when maestro compiles; the background in steps of kShadeStep seconds.
 */
class TermLook : public Palette {
 public:
  /** A color, as the tests name it. */
  using Rgb = maestro::Rgb;

  /** The background's gradient comes in steps this long. */
  static constexpr std::int64_t kShadeStep = 15;

  /** part's colors, of a line of kind that took seconds, out to out. */
  static void put(std::ostream& out, LinePart part, LineColor::Kind kind,
                  std::int64_t seconds);

  /** The colors taken away. */
  static void end(std::ostream& out);
};

/**
 * A message's line drawn (the user, 2026-12-09: "cria um classe template
 * para desenhar a linha com todoas esas mudanças"): its pieces in the rows
 * LineLayout makes for the terminal's width, each in Look's colors for its
 * part, the line's kind and how long it took. The colors end before each
 * newline: a terminal that scrolls fills the new row with the background in
 * use. Look is the policy: TermLook on a terminal, PlainLook off one, and
 * whatever the windows to come want.
 */
template <LineLook Look>
class MessageLine : public MaestroBase {
 public:
  /** A line of kind that took (or has been running) seconds. */
  MessageLine(LinePieces pieces, LineColor::Kind kind, std::int64_t seconds)
      : pieces_(std::move(pieces)), kind_(kind), seconds_(seconds) {}

  /** The line out to out on a terminal columns wide: its rows. */
  std::size_t draw(std::ostream& out, std::size_t columns) const {
    const std::vector<LineRow> rows = LineLayout::split(pieces_, columns);
    for (const LineRow& row : rows) {
      // The indent takes no color.
      if (row.indented) out << LineLayout::indent(columns);
      for (const LinePiece& piece : row.pieces) {
        Look::put(out, piece.part, kind_, seconds_);
        out << piece.text;
        Look::end(out);
      }
      out << '\n';
    }
    return rows.size();
  }

 private:
  LinePieces pieces_;
  LineColor::Kind kind_;
  std::int64_t seconds_;
};

}  // namespace maestro

#endif  // MAESTRO_MESSAGELINE_H
