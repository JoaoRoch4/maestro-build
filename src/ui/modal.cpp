// SPDX-License-Identifier: BSD-3-Clause

#include "modal.h"

#include <PCH.h>

#include "screenlook.h"
#include "shell.h"

namespace maestro {

namespace {

// Lines as paragraphs, which wrap to the modal's width.
ftxui::Element paragraphs(const std::vector<std::string>& text) {
  ftxui::Elements rows;
  for (const std::string& line : text) rows.push_back(ftxui::paragraph(line));
  return ftxui::vbox(std::move(rows));
}

// A modal is at most this wide, and leaves this many rows to the frame
// around it.
static constexpr int kModalWidth = 60;
static constexpr int kModalMargin = 8;

}  // namespace

Modal::Modal(Shell& shell, std::string id, std::string title)
    : Page(std::move(id), std::move(title)), shell_(shell) {}

std::vector<ModalButton>& Modal::list() {
  if (!buttons_) buttons_ = buttons();
  return *buttons_;
}

bool Modal::enabled(std::size_t index) {
  const ModalButton& button = list().at(index);
  return !button.enabled || button.enabled();
}

std::vector<Control> Modal::controls() {
  std::vector<Control> controls;
  for (std::size_t i = 0; i < list().size(); ++i) {
    if (!enabled(i)) continue;
    const ModalButton& button = list()[i];
    controls.push_back(Control{
        .id = button.id,
        .label = button.label(),
        .press = button.press,
    });
  }
  return controls;
}

void Modal::dismiss() { shell_.close_modal(); }

ftxui::Component Modal::make() {
  ftxui::Components row;
  for (std::size_t i = 0; i < list().size(); ++i) {
    ftxui::ButtonOption option = ftxui::ButtonOption::Border();
    // A disabled button stays on the row, dim, and its press does nothing.
    option.on_click = [this, i] {
      if (!enabled(i)) return;
      std::function<void()> press = list()[i].press;
      if (press) press();
    };
    option.transform = [this, i](const ftxui::EntryState& state) {
      if (!enabled(i)) {
        return ftxui::text(" " + list()[i].label() + " ") | ftxui::dim |
               ftxui::border;
      }
      return ScreenLook::button(list()[i].label(), state.focused, false) |
             ftxui::border |
             ftxui::color(ScreenLook::color(state.focused
                                                ? ScreenLook::ui().frame_focused
                                                : ScreenLook::ui().frame_idle));
    };
    row.push_back(ftxui::Button(option));
  }
  ftxui::Component buttons = ftxui::Container::Horizontal(row);
  ftxui::Component inside = content();
  ftxui::Component keys =
      inside ? ftxui::Container::Vertical({inside, buttons}) : buttons;

  return ftxui::Renderer(keys, [this, inside, buttons] {
    ftxui::Elements parts = {body()};
    if (inside) {
      const int rows = std::max(3, shell_.size().dimy - kModalMargin);
      parts.push_back(inside->Render() |
                      ftxui::size(ftxui::HEIGHT, ftxui::LESS_THAN, rows));
    }
    parts.push_back(ftxui::separator());
    parts.push_back(buttons->Render() | ftxui::hcenter);
    return ftxui::window(ftxui::text(" " + title() + " ") | ftxui::bold,
                         ftxui::vbox(std::move(parts))) |
           ftxui::size(ftxui::WIDTH, ftxui::LESS_THAN, kModalWidth);
  });
}

MessageModal::MessageModal(Shell& shell, std::string id, std::string title,
                           std::vector<std::string> text)
    : Modal(shell, std::move(id), std::move(title)), text_(std::move(text)) {}

ftxui::Element MessageModal::body() { return paragraphs(text_); }

std::vector<ModalButton> MessageModal::buttons() {
  return {ModalButton{
      .id = "ok",
      .label = [] { return std::string("OK"); },
      .enabled = nullptr,
      .press = [this] { shell().close_modal(); },
  }};
}

ConfirmModal::ConfirmModal(Shell& shell, std::string id, std::string title,
                           std::vector<std::string> text,
                           std::function<void()> on_ok)
    : Modal(shell, std::move(id), std::move(title)),
      text_(std::move(text)),
      on_ok_(std::move(on_ok)) {}

ftxui::Element ConfirmModal::body() { return paragraphs(text_); }

std::vector<ModalButton> ConfirmModal::buttons() {
  return {
      ModalButton{
          .id = "ok",
          .label = [] { return std::string("OK"); },
          .enabled = nullptr,
          // Closed first: on_ok may show another modal.
          .press =
              [this] {
                std::function<void()> on_ok = on_ok_;
                shell().close_modal();
                if (on_ok) on_ok();
              },
      },
      ModalButton{
          .id = "cancel",
          .label = [] { return std::string("Cancel"); },
          .enabled = nullptr,
          .press = [this] { dismiss(); },
      },
  };
}

TextModal::TextModal(Shell& shell, std::string id, std::string title,
                     std::vector<std::string> text)
    : Modal(shell, id, title),
      text_(std::move(id), std::move(title), std::move(text)) {}

ftxui::Component TextModal::content() { return text_.component(); }

std::vector<ModalButton> TextModal::buttons() {
  return {ModalButton{
      .id = "ok",
      .label = [] { return std::string("OK"); },
      .enabled = nullptr,
      .press = [this] { shell().close_modal(); },
  }};
}

ExitModal::ExitModal(Shell& shell)
    : Modal(shell, "exit", "Exit"),
      build_running_(shell.build_running()),
      opened_(shell.now()) {}

std::int64_t ExitModal::wait_left() const {
  if (!build_running_) return 0;
  const auto left = kCooldown - (shell().now() - opened_);
  if (left <= std::chrono::steady_clock::duration::zero()) return 0;
  // Whole seconds, rounded up: "OK (1)" until it presses.
  return std::chrono::ceil<std::chrono::seconds>(left).count();
}

ftxui::Element ExitModal::body() {
  if (!build_running_) return ftxui::paragraph("Exit maestro?");
  // The countdown needs frames while nothing else happens.
  if (wait_left() > 0) {
    if (ftxui::App* app = ftxui::App::Active()) app->RequestAnimationFrame();
  }
  return ftxui::vbox({
      ftxui::paragraph("A build is running.") | ftxui::bold |
          ftxui::color(ftxui::Color::Yellow),
      ftxui::paragraph("Exit ends maestro, the build and every process and "
                       "daemon it started."),
  });
}

std::vector<ModalButton> ExitModal::buttons() {
  return {
      ModalButton{
          .id = "ok",
          .label =
              [this] {
                const std::int64_t left = wait_left();
                return left > 0 ? std::format("OK ({})", left)
                                : std::string("OK");
              },
          .enabled = [this] { return wait_left() == 0; },
          .press = [this] { shell().quit(); },
      },
      ModalButton{
          .id = "cancel",
          .label = [] { return std::string("Cancel"); },
          .enabled = nullptr,
          .press = [this] { dismiss(); },
      },
  };
}

}  // namespace maestro
