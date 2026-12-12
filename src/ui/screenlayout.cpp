// SPDX-License-Identifier: BSD-3-Clause

#include "screenlayout.h"

#include <PCH.h>

#include "screenlook.h"

namespace maestro {

namespace {

// A window: heavy and neon with the keys, rounded and ash without. The
// border's color only: the content is in the theme's text color, where a
// part has none of its own (the user, 2026-12-12: "clareia o texto apagado
// da tela de boas-vindas"; the window's color reached the text before).
ftxui::Element bordered(ftxui::Element title, ftxui::Element content,
                        bool keyed) {
  const Rgb tone =
      keyed ? ScreenLook::ui().frame_focused : ScreenLook::ui().frame_idle;
  return ftxui::window(std::move(title),
                       std::move(content) | ftxui::color(ScreenLook::color(
                                                ScreenLook::ui().text)),
                       keyed ? ftxui::HEAVY : ftxui::ROUNDED) |
         ftxui::color(ScreenLook::color(tone));
}

}  // namespace

Orientation ScreenLayout::orientation_for(ftxui::Dimensions size) {
  const bool wide = size.dimx >= 2 * size.dimy;
  return wide && size.dimx >= kMinLandscapeWidth ? Orientation::kLandscape
                                                 : Orientation::kPortrait;
}

const ScreenLayout& ScreenLayout::for_size(ftxui::Dimensions size) {
  static constexpr PortraitLayout kPortrait{};
  static constexpr LandscapeLayout kLandscape{};
  switch (orientation_for(size)) {
    case Orientation::kPortrait:
      return kPortrait;
    case Orientation::kLandscape:
      return kLandscape;
  }
  return kPortrait;
}

ftxui::Element PortraitLayout::compose(ShellFrame frame) const {
  ftxui::Element tabs = ftxui::vbox({
      frame.menu_open ? std::move(frame.tab_bar)
                      : ftxui::hbox({std::move(frame.menu_toggle),
                                     std::move(frame.tab_bar)}),
      ftxui::separator() | ScreenLook::rule(),
      std::move(frame.tab) | ftxui::flex,
  });
  ftxui::Element windows = std::move(tabs) | ftxui::flex;
  if (frame.menu_open) {
    // The menu column: its title beside the ◀, the list under them.
    ftxui::Element title =
        ScreenLook::window_title(frame.menu_title, frame.menu_focused) |
        ftxui::xflex;
    ftxui::Element menu =
        ftxui::vbox({
            ftxui::hbox({std::move(title), std::move(frame.menu_toggle)}),
            std::move(frame.menu) | ftxui::flex,
        }) |
        ftxui::size(ftxui::WIDTH, ftxui::EQUAL, frame.menu_width);
    windows =
        ftxui::hbox({std::move(menu), ftxui::separator() | ScreenLook::rule(),
                     std::move(windows)});
  }
  return ftxui::vbox({
      std::move(windows) | ftxui::flex,
      ftxui::separator() | ScreenLook::rule(),
      std::move(frame.status),
  });
}

ftxui::Element LandscapeLayout::compose(ShellFrame frame) const {
  if (!frame.menu_open) {
    return ftxui::vbox({
        bordered(ftxui::hbox(
                     {std::move(frame.menu_toggle), std::move(frame.tab_bar)}),
                 std::move(frame.tab), !frame.menu_focused) |
            ftxui::flex,
        std::move(frame.status),
    });
  }
  // The ◀ on the menu window's top border, after its title.
  ftxui::Element title = ftxui::hbox({
      ScreenLook::window_title(" " + frame.menu_title + " ",
                               frame.menu_focused),
      ftxui::filler(),
      std::move(frame.menu_toggle),
  });
  return ftxui::vbox({
      ftxui::hbox({
          bordered(std::move(title), std::move(frame.menu),
                   frame.menu_focused) |
              ftxui::size(ftxui::WIDTH, ftxui::EQUAL, frame.menu_width),
          bordered(std::move(frame.tab_bar), std::move(frame.tab),
                   !frame.menu_focused) |
              ftxui::flex,
      }) | ftxui::flex,
      std::move(frame.status),
  });
}

}  // namespace maestro
