// SPDX-License-Identifier: BSD-3-Clause

#include "screenlayout.h"

#include <PCH.h>

namespace maestro {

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
      ftxui::separator(),
      std::move(frame.tab) | ftxui::flex,
  });
  ftxui::Element windows = std::move(tabs) | ftxui::flex;
  if (frame.menu_open) {
    // The menu column: its title beside the ◀, the list under them.
    ftxui::Element title =
        ftxui::text(frame.menu_title) | ftxui::bold | ftxui::xflex;
    if (frame.menu_focused) title |= ftxui::inverted;
    ftxui::Element menu =
        ftxui::vbox({
            ftxui::hbox({std::move(title), std::move(frame.menu_toggle)}),
            std::move(frame.menu) | ftxui::flex,
        }) |
        ftxui::size(ftxui::WIDTH, ftxui::EQUAL, frame.menu_width);
    windows = ftxui::hbox({std::move(menu), ftxui::separator(),
                           std::move(windows)});
  }
  return ftxui::vbox({
      std::move(windows) | ftxui::flex,
      ftxui::separator(),
      std::move(frame.status),
  });
}

ftxui::Element LandscapeLayout::compose(ShellFrame frame) const {
  const ftxui::BorderStyle menu_border =
      frame.menu_focused ? ftxui::HEAVY : ftxui::ROUNDED;
  const ftxui::BorderStyle tab_border =
      frame.menu_focused ? ftxui::ROUNDED : ftxui::HEAVY;
  if (!frame.menu_open) {
    return ftxui::vbox({
        ftxui::window(ftxui::hbox({std::move(frame.menu_toggle),
                                   std::move(frame.tab_bar)}),
                      std::move(frame.tab), tab_border) |
            ftxui::flex,
        std::move(frame.status),
    });
  }
  // The ◀ on the menu window's top border, after its title.
  ftxui::Element title = ftxui::hbox({
      ftxui::text(" " + frame.menu_title + " ") | ftxui::bold,
      ftxui::filler(),
      std::move(frame.menu_toggle),
  });
  return ftxui::vbox({
      ftxui::hbox({
          ftxui::window(std::move(title), std::move(frame.menu), menu_border) |
              ftxui::size(ftxui::WIDTH, ftxui::EQUAL, frame.menu_width),
          ftxui::window(std::move(frame.tab_bar), std::move(frame.tab),
                        tab_border) |
              ftxui::flex,
      }) | ftxui::flex,
      std::move(frame.status),
  });
}

}  // namespace maestro
