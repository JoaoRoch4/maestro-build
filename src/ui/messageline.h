// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MESSAGELINE_H
#define MAESTRO_MESSAGELINE_H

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

/** A part of a line and its text. */
struct LinePiece {
  LinePart part = LinePart::kSpace;
  std::string text;
  bool operator==(const LinePiece&) const = default;
};

/** A line, piece by piece. */
using LinePieces = std::vector<LinePiece>;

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
class PlainLook : public MaestroBase {
 public:
  static void put(std::ostream& /*out*/, LinePart /*part*/,
                  LineColor::Kind /*kind*/, std::int64_t /*seconds*/) {}
  static void end(std::ostream& /*out*/) {}
};

/**
 * termcolor's colors on a terminal.
 *
 * From a minute on, the whole line's background says how long it took
 * (heat()): a soft green, amber at three minutes, dark wine at five, lighter
 * to red 255 at fifteen and after (the user, 2026-12-09: "De cor de fundo
 * verde ameralo de até vinho escuro +5m dependo do tempo +15m vermelho
 * 255", "o fundo verde é quando passa de 1m antes é fundo do terminal senao
 * fica tudo verde", "e bota um verde mais suave"). Each part has its color
 * in three palettes: on the terminal's own background (under a minute, the
 * named colors, which follow the terminal's theme), on a dark shade and on
 * a light one (24-bit colors that read on them). The text takes its kind's
 * look: the colors it had before on the terminal's background, a weight
 * (bold, underline) on a shade.
 */
class TermLook : public MaestroBase {
 public:
  /** A color as a terminal's 24-bit escapes take it. */
  struct Rgb {
    std::uint8_t r = 0; /**< Red. */
    std::uint8_t g = 0; /**< Green. */
    std::uint8_t b = 0; /**< Blue. */
    bool operator==(const Rgb&) const = default;
  };

  /** The background of a line that took seconds; none under a minute. */
  static std::optional<Rgb> heat(std::int64_t seconds);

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
    const std::vector<std::string> rows =
        LineLayout::wrap(LineLayout::joined(pieces_), columns);
    // Where the rows are in the pieces: a piece can go on in the next row.
    std::size_t piece = 0;
    std::size_t inside = 0;
    for (std::size_t row = 0; row < rows.size(); ++row) {
      if (row > 0) out << LineLayout::indent(columns);
      std::string_view rest = rows[row];
      while (!rest.empty() && piece < pieces_.size()) {
        const std::string& text = pieces_[piece].text;
        if (inside == text.size()) {
          ++piece;
          inside = 0;
          continue;
        }
        const std::size_t taken = std::min(rest.size(), text.size() - inside);
        Look::put(out, pieces_[piece].part, kind_, seconds_);
        out << rest.substr(0, taken);
        Look::end(out);
        rest.remove_prefix(taken);
        inside += taken;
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
