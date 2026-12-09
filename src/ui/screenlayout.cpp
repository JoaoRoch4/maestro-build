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
  // The menu shows as the Menu tab's content; its title over it.
  ftxui::Element content =
      frame.menu_focused
          ? ftxui::vbox({
                ftxui::text(frame.menu_title) | ftxui::bold | ftxui::hcenter,
                std::move(frame.menu) | ftxui::flex,
            })
          : std::move(frame.tab);
  return ftxui::vbox({
      std::move(frame.tab_bar),
      ftxui::separator(),
      std::move(content) | ftxui::flex,
      ftxui::separator(),
      std::move(frame.status),
  });
}

ftxui::Element LandscapeLayout::compose(ShellFrame frame) const {
  const ftxui::BorderStyle menu_border =
      frame.menu_focused ? ftxui::HEAVY : ftxui::ROUNDED;
  const ftxui::BorderStyle tab_border =
      frame.menu_focused ? ftxui::ROUNDED : ftxui::HEAVY;
  return ftxui::vbox({
      ftxui::hbox({
          ftxui::window(ftxui::text(" " + frame.menu_title + " ") | ftxui::bold,
                        std::move(frame.menu), menu_border) |
              ftxui::size(ftxui::WIDTH, ftxui::EQUAL, kMenuWidth),
          ftxui::window(std::move(frame.tab_bar), std::move(frame.tab),
                        tab_border) |
              ftxui::flex,
      }) | ftxui::flex,
      std::move(frame.status),
  });
}

}  // namespace maestro
