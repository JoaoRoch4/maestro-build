// SPDX-License-Identifier: BSD-3-Clause

// A message's line: its rows on the terminal, the background by how long
// it took, and each part in its colors, drawn by MessageLine with the
// terminal's look or none.

#include <PCH.h>

#include "messageline.h"

using maestro::LineLayout;
using maestro::LinePart;
using maestro::LinePieces;
using maestro::MessageLine;
using maestro::Paint;
using maestro::PlainLook;
using maestro::TermLook;

// Both looks are what MessageLine takes.
static_assert(maestro::LineLook<TermLook>);
static_assert(maestro::LineLook<PlainLook>);

// A 24-bit color goes in a constexpr table beside a named one.
static_assert(std::to_array<Paint>({&termcolor::cyan<char>,
                                    maestro::kInk<1, 2, 3>})[1] ==
              &termcolor::color<1, 2, 3, char>);

namespace {

LinePieces sample() {
  return {{.part = LinePart::kNumber, .text = "#1"},
          {.part = LinePart::kSpace, .text = " "},
          {.part = LinePart::kText, .text = "abcdefghijklmnopqrstuvwxyz"}};
}

// What TermLook::put() writes for part of a plain line that took seconds.
std::string drawn(LinePart part, std::int64_t seconds) {
  std::ostringstream out;
  termcolor::colorize(out);
  TermLook::put(out, part, maestro::LineColor::Kind::kPlain, seconds);
  return out.str();
}

// paint's escape, as a colorized stream gets it.
std::string escape(Paint paint) {
  std::ostringstream out;
  out << termcolor::colorize << paint;
  return out.str();
}

// The theme's background, PowerShell's console blue (#012456).
constexpr Paint kBack = maestro::kPaper<0x01, 0x24, 0x56>;

// The end of a row: n columns of background, the erase to the row's end.
std::string band_end(Paint background, std::size_t n) {
  std::ostringstream out;
  out << termcolor::colorize << background << std::string(n, ' ') << "\x1b[K"
      << termcolor::reset << '\n';
  return out.str();
}

// NO_COLOR as the test found it, put back when this goes.
class NoColorKept {
 public:
  NoColorKept() {
    if (const char* value = std::getenv("NO_COLOR"); value != nullptr) {
      old_ = value;
    }
  }
  ~NoColorKept() {
    if (old_.has_value()) {
      setenv("NO_COLOR", old_->c_str(), 1);
    } else {
      unsetenv("NO_COLOR");
    }
  }
  NoColorKept(const NoColorKept&) = delete;
  NoColorKept& operator=(const NoColorKept&) = delete;

 private:
  std::optional<std::string> old_;
};

// stdout on a pseudo-terminal while this lives, so isatty() says yes; the
// old stdout back when it goes. on() is false if no pty could be had, and
// then stdout never moved.
class StdoutOnPty {
 public:
  StdoutOnPty() {
    master_ = posix_openpt(O_RDWR | O_NOCTTY);
    if (master_ < 0 || grantpt(master_) != 0 || unlockpt(master_) != 0) {
      return;
    }
    const char* name = ptsname(master_);
    if (name == nullptr) return;
    // O_NOCTTY: the slave never becomes the test's controlling terminal.
    slave_ = open(name, O_RDWR | O_NOCTTY);
    if (slave_ < 0) return;
    // What is already buffered goes to the old stdout, not to the pty.
    std::cout.flush();
    std::fflush(stdout);
    saved_ = dup(STDOUT_FILENO);
    if (saved_ < 0 || dup2(slave_, STDOUT_FILENO) < 0) return;
    on_ = true;
  }
  ~StdoutOnPty() {
    if (on_) {
      std::cout.flush();
      std::fflush(stdout);
      dup2(saved_, STDOUT_FILENO);
    }
    // The master last: until stdout is back, the pty must stay open.
    for (const int fd : {saved_, slave_, master_}) {
      if (fd >= 0) close(fd);
    }
  }
  StdoutOnPty(const StdoutOnPty&) = delete;
  StdoutOnPty& operator=(const StdoutOnPty&) = delete;

  bool on() const { return on_; }

 private:
  int master_ = -1;
  int slave_ = -1;
  int saved_ = -1;
  bool on_ = false;
};

}  // namespace

TEST_CASE("the rows a message takes", "[messageline]") {
  CHECK(LineLayout::rows("", 10) == 1);
  CHECK(LineLayout::rows("abc", 10) == 1);
  // One column short of the width; the rows after the first behind the
  // indent (four columns).
  CHECK(LineLayout::rows("012345678", 10) == 1);
  CHECK(LineLayout::wrap("0123456789abcd", 10) ==
        std::vector<std::string>{"012345678", "9abcd"});
  CHECK(LineLayout::rows("0123456789abcde", 10) == 3);
  // No room for the indent on a narrow terminal; a UTF-8 character whole.
  CHECK(LineLayout::indent(3).empty());
  CHECK(LineLayout::wrap("ação", 3) == std::vector<std::string>{"aç", "ão"});
  CHECK(LineLayout::joined(sample()) == "#1 abcdefghijklmnopqrstuvwxyz");
}

TEST_CASE("the background by how long a line took", "[messageline]") {
  using Rgb = TermLook::Rgb;
  constexpr Rgb kGreen{.r = 58, .g = 102, .b = 72};
  constexpr Rgb kAmber{.r = 214, .g = 150, .b = 30};
  constexpr Rgb kWine{.r = 94, .g = 18, .b = 36};
  constexpr Rgb kRed{.r = 255, .g = 0, .b = 0};
  // Under a minute, the terminal's own.
  CHECK_FALSE(TermLook::heat(0).has_value());
  CHECK_FALSE(TermLook::heat(59).has_value());
  CHECK(TermLook::heat(60) == kGreen);
  CHECK(TermLook::heat(180) == kAmber);
  CHECK(TermLook::heat(299) != kWine);
  CHECK(TermLook::heat(300) == kWine);
  // From five to fifteen minutes, lighter to the red.
  CHECK(TermLook::heat(600)->r > kWine.r);
  CHECK(TermLook::heat(600)->r < kRed.r);
  CHECK(TermLook::heat(900) == kRed);
  CHECK(TermLook::heat(5000) == kRed);
}

TEST_CASE("without a look: the rows, behind the indent", "[messageline]") {
  std::ostringstream out;
  const std::size_t rows =
      MessageLine<PlainLook>(sample(), maestro::LineColor::Kind::kPlain, 0)
          .draw(out, 12);
  CHECK(rows == 4);
  CHECK(out.str() ==
        "#1 abcdefgh\n"
        "    ijklmno\n"
        "    pqrstuv\n"
        "    wxyz\n");
}

TEST_CASE("the terminal's look: a part goes on past the indent in its colors",
          "[messageline]") {
  std::ostringstream out;
  out << termcolor::colorize;
  MessageLine<TermLook>(sample(), maestro::LineColor::Kind::kError, 0)
      .draw(out, 12);
  // Under a minute, the theme's background and the tones for a dark one;
  // the error's weight as before.
  std::ostringstream want;
  want << termcolor::colorize << kBack << maestro::kInk<215, 215, 215> << "#1"
       << termcolor::reset << kBack << " " << termcolor::reset << kBack
       << maestro::kInk<255, 255, 255> << termcolor::bold << termcolor::red
       << "abcdefgh" << termcolor::reset
       << band_end(kBack, 0)
       // The indent in the background; the text's colors come back after it.
       << kBack << LineLayout::kIndent << termcolor::reset << kBack
       << maestro::kInk<255, 255, 255> << termcolor::bold << termcolor::red
       << "ijklmno" << termcolor::reset << band_end(kBack, 0);
  CHECK(out.str().starts_with(want.str()));
}

// The edges the move to owl::term::print must keep (the plan's Review
// Focus): a terminal narrower than the indent, seconds outside the
// gradient's stops, a part without tones, and NO_COLOR set but empty.

TEST_CASE("the rows at the narrowest widths", "[messageline]") {
  CHECK(LineLayout::rows("abc", 0) == 3);
  CHECK(LineLayout::rows("abc", 1) == 3);
  CHECK(LineLayout::wrap("abc", 2) == std::vector<std::string>{"a", "b", "c"});
  CHECK(LineLayout::indent(2).empty());
}

TEST_CASE("the background outside the stops", "[messageline]") {
  CHECK_FALSE(TermLook::heat(-5).has_value());
  CHECK(TermLook::heat(7 * 24 * 3600) ==
        TermLook::Rgb{.r = 255, .g = 0, .b = 0});
  // What put() draws there: the theme's background under the first stop,
  // however far below it, and the last stop's red however far past it.
  CHECK(drawn(LinePart::kText, -5).starts_with(escape(kBack)));
  CHECK(drawn(LinePart::kText, std::numeric_limits<std::int64_t>::min())
            .starts_with(escape(kBack)));
  CHECK(drawn(LinePart::kText, std::numeric_limits<std::int64_t>::max())
            .starts_with(escape(termcolor::on_color<255, 0, 0, char>)));
}

TEST_CASE("a part without tones", "[messageline]") {
  std::ostringstream out;
  termcolor::colorize(out);
  TermLook::put(out, LinePart::kSpace, maestro::LineColor::Kind::kPlain, 0);
  // The theme's background alone.
  CHECK(out.str() == escape(kBack));
  // On a shade, the background alone: at 120 s, four steps of 15 s past
  // the minute, halfway from the green to the amber.
  CHECK(drawn(LinePart::kSpace, 120) ==
        escape(termcolor::on_color<136, 126, 51, char>));
}

// The theme's background (the user, 2026-12-12: "desenha o fundo tbm por
// deixar o do termux buga", "tipo o do powershell 7"): each row a band the
// terminal's width, its last column painted by the erase.
TEST_CASE("the background: a band the terminal's width", "[messageline]") {
  const LinePieces abc{{.part = LinePart::kText, .text = "abc"}};
  const auto draw = [&abc](std::size_t columns) {
    std::ostringstream out;
    out << termcolor::colorize;
    MessageLine<TermLook>(abc, maestro::LineColor::Kind::kPlain, 0)
        .draw(out, columns);
    return out.str();
  };
  std::ostringstream want;
  want << termcolor::colorize << kBack << maestro::kInk<255, 255, 255> << "abc"
       << termcolor::reset << band_end(kBack, 8);
  CHECK(draw(12) == want.str());
  // Narrower than the indent: no row pads a negative count, each still ends
  // in the erase.
  for (const std::size_t columns : {3U, 1U}) {
    const std::string drawn_rows = draw(columns);
    CHECK(drawn_rows.size() < 400);
    std::size_t rows = 0;
    for (std::size_t at = drawn_rows.find('\n'); at != std::string::npos;
         at = drawn_rows.find('\n', at + 1)) {
      ++rows;
      std::ostringstream end;
      end << termcolor::colorize << "\x1b[K" << termcolor::reset;
      CHECK(drawn_rows.substr(0, at).ends_with(end.str()));
    }
    CHECK(rows == LineLayout::rows("abc", columns));
  }
  // Without a look, no trailing space.
  std::ostringstream plain;
  MessageLine<PlainLook>(abc, maestro::LineColor::Kind::kPlain, 0)
      .draw(plain, 12);
  CHECK(plain.str() == "abc\n");
  // On a shade the band is the shade's: at 60 s, the green.
  std::ostringstream shaded;
  shaded << termcolor::colorize;
  MessageLine<TermLook>(abc, maestro::LineColor::Kind::kPlain, 60)
      .draw(shaded, 12);
  CHECK(shaded.str().ends_with(
      band_end(termcolor::on_color<58, 102, 72, char>, 8)));
}

// colors_wanted() asks isatty() too: off a terminal (ctest's pipe) it is false
// whatever NO_COLOR says. So stdout goes on a pseudo-terminal while wanted() is
// asked, and Catch2 checks the answers only once stdout is back.
TEST_CASE("NO_COLOR empty", "[messageline]") {
  const NoColorKept kept;
  bool on_terminal = false;
  bool wanted_unset = false;
  bool wanted_empty = true;
  {
    const StdoutOnPty pty;
    if (pty.on()) {
      on_terminal = true;
      unsetenv("NO_COLOR");
      wanted_unset = maestro::LineColor::wanted();
      setenv("NO_COLOR", "", 1);
      wanted_empty = maestro::LineColor::wanted();
    }
  }
  setenv("NO_COLOR", "", 1);
  CHECK_FALSE(maestro::LineColor::wanted());
  if (!on_terminal) SKIP("no pseudo-terminal to put stdout on");
  // On a terminal without NO_COLOR the colors are wanted: wanted() got past
  // isatty() to NO_COLOR, and NO_COLOR set but empty turns them off.
  CHECK(wanted_unset);
  CHECK_FALSE(wanted_empty);
}
