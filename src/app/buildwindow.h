// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_BUILDWINDOW_H
#define MAESTRO_BUILDWINDOW_H

#include <PCH.h>

#include "attributes.h"
#include "buildpage.h"
#include "docscontrol.h"
#include "front.h"
#include "logcopy.h"
#include "menu_model.h"
#include "shell.h"

namespace maestro {

class MainMenu;

/**
 * What the window runs, apart from how it shows it: a build's worker
 * (FrontRun) or maestro rebuilding itself (SelfRun, selfwindow.h; the user,
 * 2026-12-10: "Adicione uma aba e as funçoes do maestro self e integralas no
 * proprio console"). Each process it starts writes the run's log; the
 * window follows it. Called from the reader's thread: it may wait.
 */
class WindowRun : public MaestroBase {
 public:
  WindowRun() = default;
  WindowRun(const WindowRun&) = delete;
  WindowRun& operator=(const WindowRun&) = delete;
  virtual ~WindowRun() = default;

  /** Whether worker ended, and its code (reaped then: asked once). */
  [[nodiscard]] virtual std::optional<int> exited(pid_t worker) = 0;
  /** Stop and Pause: run's processes ended (their group). */
  virtual void stop(const Front::Started& run) = 0;
  /** Resume: first again, on its log, once the paused one ended. */
  [[nodiscard]] virtual std::expected<Front::Started, std::string> restart(
      const Front::Started& first) = 0;
};

/** A build's worker, as the Front started it. */
class FrontRun : public WindowRun {
 public:
  explicit FrontRun(Front& front) : source_(front) {}

  [[nodiscard]] std::optional<int> exited(pid_t worker) override {
    return source_.exited(worker);
  }
  void stop(const Front::Started& run) override {
    static_cast<void>(Front::stop(run.log));  // Gone already: nothing.
  }
  [[nodiscard]] std::expected<Front::Started, std::string> restart(
      const Front::Started& first) override {
    return source_.restart(first);
  }

 private:
  Front& source_;
};

/**
 * A build's worker another maestro started and left in the background, that
 * a new `maestro` opens again (the user, 2026-12-20: "ele tinha que abrir o
 * que já está aberto e retomar a compilação que já estava indo"). It is not
 * this process's child, so its end is seen in /proc and its code read from
 * the last line of its log; a Resume after a Pause starts a child of this
 * maestro, which the Front reaps as always.
 */
class AdoptedRun : public WindowRun {
 public:
  AdoptedRun(Front& front, pid_t adopted, std::filesystem::path log,
             Runs::CmdlineOf cmdline_of = &Runs::proc_cmdline)
      : source_(front),
        adopted_(adopted),
        log_(std::move(log)),
        cmdline_of_(cmdline_of) {}

  [[nodiscard]] std::optional<int> exited(pid_t worker) override {
    if (worker != adopted_) return source_.exited(worker);
    if (Runs::is_worker(cmdline_of_(worker))) return std::nullopt;
    return Runs::ended_with(log_);
  }
  void stop(const Front::Started& run) override {
    static_cast<void>(Front::stop(run.log));  // Gone already: nothing.
  }
  [[nodiscard]] std::expected<Front::Started, std::string> restart(
      const Front::Started& first) override {
    return source_.restart(first);
  }

 private:
  Front& source_;
  pid_t adopted_;
  std::filesystem::path log_;
  Runs::CmdlineOf cmdline_of_;
};

/**
 * The run in the app's windows (the user, 2026-12-09: "o que é mais
 * essencial que eu quero é que o build não trave o terminal inteiro", "tipo
 * o nvtop que janelas internas para os gráficos que não consomem o
 * terminal", "e o emacs mesmo que é praticamente uma interface gráfica
 * completa dentro do terminal"): the Shell full screen, the main menu in its
 * window and the build in a tab (BuildPage), while the worker builds in its
 * own process ("jogar toda essa parte de build em si para outro processo e
 * aí o processo atual só [cuida da] interface e captura o log que o outro
 * processo gera": it already was, since the Front).
 *
 * Two threads: the loop's (the Shell and its pages) and a reader
 * (std::jthread) that reads the log, sees the worker end and does what the
 * buttons ask: stopping a run waits for its pid file (up to 10 s), which
 * the screen must never wait for. The reader never touches a page: what it
 * finds waits in the inbox, which the loop's thread empties onto the page
 * (Shell::wake()), so nothing is lost before the loop starts or after it
 * ends.
 */
class BuildWindow : public BuildControls {
 public:
  /**
   * The run (its title preset), the menu's model, what Copy log does, and
   * the Doxygen host the menu's Docs starts (none: no Docs).
   */
  BuildWindow(WindowRun& run, MenuModel& model, LogCopy& copier,
              std::string preset, DocsControl* docs = nullptr);
  ~BuildWindow() override;
  BuildWindow(const BuildWindow&) = delete;
  BuildWindow& operator=(const BuildWindow&) = delete;

  /**
   * The windows until the user leaves them, over the worker started: its
   * exit code (130 for a run paused and not resumed); nullopt when it was
   * left running (Background). The run's summary goes to terminal after,
   * when the screen is the terminal's again.
   */
  std::optional<int> run(const Front::Started& started, std::ostream& terminal);

  /**
   * What the main menu chose once the run had ended (Build, Again, Tail…:
   * while it builds, the menu's actions wait); nullopt for Exit, Background
   * or Close. The Session runs it next.
   */
  [[nodiscard]] std::optional<MenuAction> next() const;

  void stop() override;
  void pause() override;
  void resume() override;
  void copy_log() override;
  void copy_error() override;
  void background() override;
  void closed(std::string summary) override;

 private:
  /** What a button asked the reader to do. */
  enum class Request { kNone, kStop, kPause, kResume };

  /** What a copy button asks of the LogCopy; null for nothing asked. */
  using CopyOf = std::string (LogCopy::*)(const std::filesystem::path& log);

  /** What the reader found that the page hasn't shown yet. */
  struct Inbox {
    std::vector<std::string> lines;
    std::int64_t elapsed = 0;
    /** The run ended (not paused): its seconds and its code. */
    std::optional<std::pair<std::int64_t, int>> ended;
    /** How Copy log went, for the page's note. */
    std::optional<std::string> note;
  };

  // The reader's loop, until stop is requested.
  void read(const std::stop_token& stop) MAESTRO_EXCLUDES(mutex_);
  // A request taken by the reader, on the run now.
  void act(Request request) MAESTRO_EXCLUDES(mutex_);
  // Stop and Pause: the worker ended, pausing or not (reader).
  void end_worker(bool pausing) MAESTRO_EXCLUDES(mutex_);
  // Resume: the paused worker gone, the same build again (reader).
  void restart() MAESTRO_EXCLUDES(mutex_);
  // Copy log or Copy error, when asked: it copied, its note (reader).
  void copy_if_asked() MAESTRO_EXCLUDES(mutex_);
  // A request for the reader.
  void ask(Request request) MAESTRO_EXCLUDES(mutex_);
  // The inbox onto the page (the loop's thread, or after it).
  void drain() MAESTRO_EXCLUDES(mutex_);
  // The run's seconds so far.
  [[nodiscard]] std::int64_t elapsed() const;

  WindowRun& source_;
  MenuModel& model_;
  LogCopy& copier_;
  std::string preset_;
  DocsControl* docs_;
  // The build's tab: the Shell owns it; it can't be closed while it runs,
  // and closed() empties this when it goes. Declared before shell_, so
  // that it outlives the Shell, which ends the page (and calls closed())
  // when it goes.
  BuildPage* page_ = nullptr;
  // The menu, the Shell's for as long as it lives: told how the run ended.
  MainMenu* menu_ = nullptr;
  // What the page's summary said when it went (closed()).
  std::string closed_summary_;
  Shell shell_;
  // Background, or the run's Close: the worker goes on (UI thread only).
  bool left_ = false;
  // When the run began (its log's name): set before the reader starts.
  std::time_t start_ = 0;

  Mutex mutex_;
  // The run as it started: Resume starts the same one on its log.
  std::optional<Front::Started> first_ MAESTRO_GUARDED_BY(mutex_);
  // The worker now (Resume starts another); none once it ended.
  std::optional<Front::Started> run_ MAESTRO_GUARDED_BY(mutex_);
  // The worker's code, once it ended and wasn't paused.
  std::optional<int> code_ MAESTRO_GUARDED_BY(mutex_);
  Request request_ MAESTRO_GUARDED_BY(mutex_) = Request::kNone;
  bool paused_ MAESTRO_GUARDED_BY(mutex_) = false;
  // Copy log or Copy error asked (what copies it), apart from request_:
  // neither takes the other's place.
  CopyOf copy_asked_ MAESTRO_GUARDED_BY(mutex_) = nullptr;
  Inbox inbox_ MAESTRO_GUARDED_BY(mutex_);
};

}  // namespace maestro

#endif  // MAESTRO_BUILDWINDOW_H
