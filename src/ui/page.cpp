// SPDX-License-Identifier: BSD-3-Clause

#include "page.h"

#include <PCH.h>

namespace maestro {

Page::Page(std::string id, std::string title)
    : id_(std::move(id)), title_(std::move(title)) {}

ftxui::Component Page::component() {
  if (!component_) component_ = make();
  return component_;
}

}  // namespace maestro
