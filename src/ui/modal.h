// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MODAL_H
#define MAESTRO_MODAL_H

#include <PCH.h>

#include "page.h"
#include "scrollpage.h"

namespace maestro {

class Shell;

/** One of a modal's buttons, left to right under it. */
struct ModalButton {
  std::string id;
  /** What it says, asked at every frame (Exit's "OK (3)"). */
  std::function<std::string()> label;
  /** Whether it presses now; nullptr: always. A disabled one is dim. */
  std::function<bool()> enabled;
  std::function<void()> press;
};

/**
 * A window over the others, centered, that takes every key until it closes
 * (Shell::show(), Shell::close_modal()): text (body()), maybe something to
 * work with (content()), and buttons. Esc and Ctrl+C on it call dismiss(),
 * which closes it.
 */
class Modal : public Page {
 public:
  Modal(Shell& shell, std::string id, std::string title);

  /** The buttons that press now. */
  std::vector<Control> controls() override;
  /** Esc on it: Cancel, by default closing it. */
  virtual void dismiss();

 protected:
  /** The text above the buttons, drawn at every frame. */
  virtual ftxui::Element body() = 0;
  /** Something interactive between the text and the buttons; none. */
  virtual ftxui::Component content() { return nullptr; }
  /** The buttons: called once. */
  virtual std::vector<ModalButton> buttons() = 0;

  ftxui::Component make() override;
  [[nodiscard]] Shell& shell() const { return shell_; }

 private:
  std::vector<ModalButton>& list();
  bool enabled(std::size_t index);

  Shell& shell_;
  std::optional<std::vector<ModalButton>> buttons_;
};

/** Text and OK (a placeholder's "later", a build that can't run). */
class MessageModal : public Modal {
 public:
  MessageModal(Shell& shell, std::string id, std::string title,
               std::vector<std::string> text);

 protected:
  ftxui::Element body() override;
  std::vector<ModalButton> buttons() override;

 private:
  std::vector<std::string> text_;
};

/** Text, OK and Cancel; OK closes it and then calls on_ok. */
class ConfirmModal : public Modal {
 public:
  ConfirmModal(Shell& shell, std::string id, std::string title,
               std::vector<std::string> text, std::function<void()> on_ok);

 protected:
  ftxui::Element body() override;
  std::vector<ModalButton> buttons() override;

 private:
  std::vector<std::string> text_;
  std::function<void()> on_ok_;
};

/**
 * Scrollable text and OK (About: the user, "modal scrolável"): a TextPage
 * inside, so the keys and the wheel scroll it as they do a tab.
 */
class TextModal : public Modal {
 public:
  TextModal(Shell& shell, std::string id, std::string title,
            std::vector<std::string> text);

 protected:
  ftxui::Element body() override { return ftxui::emptyElement(); }
  ftxui::Component content() override;
  std::vector<ModalButton> buttons() override;

 private:
  TextPage text_;
};

/**
 * Exit (the user, 2026-12-06): with nothing running, OK or Cancel; with a
 * build running, a warning and an OK that waits kCooldown before it
 * presses. OK ends maestro (Shell::quit()); ending the build, its
 * subprocesses and daemons is the process tracker's, still to come.
 */
class ExitModal : public Modal {
 public:
  static constexpr std::chrono::seconds kCooldown{5};

  explicit ExitModal(Shell& shell);

  /** The seconds OK still waits; 0 when it presses. */
  [[nodiscard]] std::int64_t wait_left() const;

 protected:
  ftxui::Element body() override;
  std::vector<ModalButton> buttons() override;

 private:
  bool build_running_;
  std::chrono::steady_clock::time_point opened_;
};

}  // namespace maestro

#endif  // MAESTRO_MODAL_H
