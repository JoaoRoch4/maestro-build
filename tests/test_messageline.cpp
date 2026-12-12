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
  std::ostringstream want;
  want << termcolor::colorize << termcolor::magenta << "#1" << termcolor::reset
       << " " << termcolor::reset << termcolor::bold << termcolor::red
       << "abcdefgh" << termcolor::reset
       << '\n'
       // The indent takes no color; the text's come back after it.
       << LineLayout::kIndent << termcolor::bold << termcolor::red << "ijklmno"
       << termcolor::reset << '\n';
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
  // What put() draws there: no background under the first stop, however far
  // below it, and the last stop's red however far past it.
  constexpr std::string_view kBackground = "\x1b[48;2;";
  CHECK_FALSE(drawn(LinePart::kText, -5).contains(kBackground));
  CHECK_FALSE(drawn(LinePart::kText, std::numeric_limits<std::int64_t>::min())
                  .contains(kBackground));
  CHECK(drawn(LinePart::kText, std::numeric_limits<std::int64_t>::max())
            .starts_with(escape(termcolor::on_color<255, 0, 0, char>)));
}

TEST_CASE("a part without tones", "[messageline]") {
  std::ostringstream out;
  termcolor::colorize(out);
  TermLook::put(out, LinePart::kSpace, maestro::LineColor::Kind::kPlain, 0);
  CHECK(out.str().empty());
  // On a shade, the background alone: at 120 s, four steps of 15 s past
  // the minute, halfway from the green to the amber.
  CHECK(drawn(LinePart::kSpace, 120) ==
        escape(termcolor::on_color<136, 126, 51, char>));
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
