// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_BUILDPAGE_H
#define MAESTRO_BUILDPAGE_H

#include <PCH.h>

#include "buildview.h"
#include "maestrobase.h"
#include "page.h"

namespace maestro {

/**
 * What the build's window does to the build (BuildPage's buttons). The
 * build is another process (`maestro step worker`, through `native`) that
 * writes the run's log; the window only reads the log, so these act on
 * that process: the Front gives the real ones, the tests their own.
 */
class BuildControls : public MaestroBase {
 public:
  BuildControls() = default;
  BuildControls(const BuildControls&) = delete;
  BuildControls& operator=(const BuildControls&) = delete;
  virtual ~BuildControls() = default;

  /** Stop: the build ends, its boost undone. */
  virtual void stop() = 0;
  /**
   * Pause (the user, 2026-12-09: "o pausar podia ser ele guarda o que já
   * foi compilado e depois volta usando o cache que já foi criado"): the
   * build stops as stop() does, keeping everything it made.
   */
  virtual void pause() = 0;
  /** Resume: the same build again, from what pause() kept. */
  virtual void resume() = 0;
  /**
   * Copy log (the user, 2026-12-22: "cria um botao copiar arquivo de log"):
   * the run's whole log file into the Download folder, and its text onto the
   * phone's clipboard (LogCopy), whatever the run is doing; BuildPage::note()
   * says how it went.
   */
  virtual void copy_log() = 0;
  /**
   * Copy error (the user, 2026-12-22: "copiar bloco de erro do começo do
   * erro ao fim"): as copy_log(), from the first error to the log's end.
   */
  virtual void copy_error() = 0;
  /** Background: the window goes, the build goes on (maestro tail). */
  virtual void background() = 0;
  /**
   * The page goes (its tab closed, or the Shell's end): summary is what its
   * summary() said last, for the terminal once the window is gone.
   */
  virtual void closed(std::string summary) = 0;
};

/** What the run is doing, for the buttons. */
enum class RunState {
  kRunning, /**< The worker builds. */
  kPaused,  /**< Paused: Resume takes it on. */
  kEnded,   /**< The worker ended (or was stopped). */
};

/**
 * The build in a window of its own (the user, 2026-12-09: "uma janelinha
 * mais interessante em que o log do build é a sua parte da janela", "tipo
 * o nvtop que janelas internas para os gráficos que não consomem o
 * terminal"): the buttons on top (Stop, Pause or Resume, Lock, Background:
 * "botões em cima para parar, para pausar e tal"; Copy log and,
 * for a run that failed, Copy error since 2026-12-22), a note under them when
 * there is one, the log's messages under them in the Palette's colors
 * (ScreenLook), and the floor last.
 *
 * Lock (the user: "trancar significa que volta o auto scroll e destrancar
 * eu posso rolar para onde eu quiser"): locked, the log follows its end as
 * lines come; unlocked, it stays where it was left, and the arrows, PageUp
 * and PageDown, Home and End and the wheel (a finger's swipe in Termux)
 * move it. Scrolling while locked unlocks it; only Lock (or End) locks it
 * again. The terminal never jumps: the window draws the log, not the
 * terminal's scrollback.
 *
 * The lines come from the log the worker writes (append(), tick()), on the
 * UI thread: Shell::post() from the thread that reads the log.
 */
class BuildPage : public Page {
 public:
  /** Its tab's id, by which the menu's Build finds it. */
  static constexpr std::string_view kId = "build";

  /** The build's window: preset names it; controls act on the build. */
  BuildPage(std::string preset, BuildControls& controls);
  /** Hands the summary to controls (closed()): the page's last word. */
  ~BuildPage() override;
  BuildPage(const BuildPage&) = delete;
  BuildPage& operator=(const BuildPage&) = delete;

  /** A line of the run's log, its newline included or not. */
  void append(std::string_view line);
  /** The run's time now, in seconds: the spinner a step on. */
  void tick(std::int64_t elapsed);
  /** The worker ended after total seconds, with code. */
  void ended(std::int64_t total, int code);

  /** A line under the buttons (where the log's copy is), until the next. */
  void note(std::string text) { note_ = std::move(text); }

  /**
   * Whether the run still holds the window: building, or paused (Resume
   * takes it on), until it ends. Another build waits meanwhile.
   */
  [[nodiscard]] bool busy() const { return state_ != RunState::kEnded; }

  /** Whether the log follows its end (Lock on). */
  [[nodiscard]] bool locked() const { return locked_; }
  /** What the run is doing now. */
  [[nodiscard]] RunState state() const { return state_; }
  /** The first of the log's rows shown, when unlocked. */
  [[nodiscard]] std::size_t top() const { return top_; }
  /**
   * The run's summary (each phase's time), at its end or, before, at the
   * time it has run: what the terminal gets when the window goes.
   */
  [[nodiscard]] std::string summary() const;
  /** While the worker builds, the tab stays (Stop or Background first). */
  [[nodiscard]] bool closable() const override {
    return state_ != RunState::kRunning;
  }

  /** Lock on or off, as its button does. */
  void lock(bool on);

  std::vector<Control> controls() override;

 protected:
  ftxui::Component make() override;

 private:
  // A button on top, as a row of a table: what it says now, whether it is
  // there now, whether it is on (Lock), what it does. Plain function
  // pointers, the rule 11's ("não por std function que ocupa heap").
  struct Button {
    std::string_view id;
    std::string (*label)(const BuildPage& page);
    bool (*shown)(const BuildPage& page);
    bool (*on)(const BuildPage& page);
    void (*press)(BuildPage& page);
  };
  // The buttons, in their order: a member, so their lambdas reach the page.
  static std::span<const Button> buttons();

  // The log's rows for a window columns wide, each in its colors.
  ftxui::Elements rows(std::size_t columns) const;
  // The log's area in the last frame (before the first, a terminal's).
  std::size_t columns() const;
  std::size_t height() const;
  // A key or the wheel on the log: whether it moved it.
  bool scroll_event(const ftxui::Event& event);
  // The log moved by lines (up when negative): up unlocks it.
  void scroll(std::ptrdiff_t lines);
  // A button's press, by its id.
  void press(std::string_view id);

  BuildControls& controls_;
  BuildView view_;
  RunState state_ = RunState::kRunning;
  std::optional<std::int64_t> total_;
  std::optional<int> code_;
  bool locked_ = true;
  // An error in the log so far (LineColor::starts_error()).
  bool error_seen_ = false;
  std::string note_;
  std::size_t top_ = 0;
  // The log's rows in the last frame.
  std::size_t shown_rows_ = 0;
  // The log's area in the last frame: its width and height.
  ftxui::Box box_;
};

}  // namespace maestro

#endif  // MAESTRO_BUILDPAGE_H
