// SPDX-License-Identifier: BSD-3-Clause

#include "buildwindow.h"

#include <PCH.h>

#include "mainmenu.h"
#include "runlog.h"
#include "runs.h"

namespace maestro {

namespace {

// How often the reader looks at the log: the spinner's frame.
constexpr auto kReadEvery = std::chrono::milliseconds(200);
// How long Resume waits for the paused worker to end (its daemons too).
constexpr auto kPausedEnds = std::chrono::seconds(30);

}  // namespace

BuildWindow::BuildWindow(WindowRun& source, MenuModel& model, LogCopy& copier,
                         std::string preset, DocsControl* docs)
    : source_(source),
      model_(model),
      copier_(copier),
      preset_(std::move(preset)),
      docs_(docs),
      shell_(ShellHooks{
          .size = [] { return ftxui::Terminal::Size(); },
          .now = [] { return std::chrono::steady_clock::now(); },
          // Exit's modal waits before its OK while the build runs, and the
          // menu's actions wait for it (Shell::finish()).
          .build_running = [this] { return page_ != nullptr && page_->busy(); },
          // Another run's worker (one left in the background before): the
          // next Build waits for it too, once this one has ended.
          .other_run = [] { return Runs().running().has_value(); },
          // The menu's Background is the page's button.
          .background = [this] { background(); },
      }) {}

BuildWindow::~BuildWindow() = default;

std::optional<int> BuildWindow::run(const Front::Started& started,
                                    std::ostream& terminal) {
  start_ = RunLog::start_of(started.log).value_or(std::time(nullptr));
  {
    MutexLock lock(mutex_);
    first_ = started;
    run_ = started;
  }
  auto menu =
      std::make_unique<MainMenu>(shell_, model_, PreviousBuild{}, docs_);
  menu_ = menu.get();
  shell_.set_menu(std::move(menu));
  auto page = std::make_unique<BuildPage>(preset_, *this);
  page_ = page.get();
  shell_.open(std::move(page));
  {
    std::jthread reader([this](const std::stop_token& stop) { read(stop); });
    auto app = ftxui::App::Fullscreen();
    // Ctrl+C is the Shell's (Exit's modal), not the end of maestro.
    app.ForceHandleCtrlC(false);
    static_cast<void>(shell_.run(app));
  }
  // The reader has ended (the jthread joined it): what it found last.
  drain();
  std::optional<Front::Started> running;
  {
    MutexLock lock(mutex_);
    running = run_;
  }
  if (running && left_) {
    terminal << std::format(
        "maestro: the run goes on in the background: maestro tail follows "
        "it; {}\n",
        Front::kStopHint);
    return std::nullopt;
  }
  if (running) {
    // Exit's OK with the build running (the user, AutorTodo.md: "o
    // executável do maestro e a build são encerrados"): stopped, and
    // followed to its end, which undoes the boost.
    terminal << "maestro: stopping the run\n";
    terminal.flush();
    source_.stop(*running);
    std::optional<int> code;
    while (!(code = source_.exited(running->worker))) {
      std::this_thread::sleep_for(kReadEvery);
    }
    if (page_ != nullptr) page_->ended(elapsed(), *code);
    MutexLock lock(mutex_);
    code_ = code;
  }
  // The tab may be gone (C-x k on an ended run, then Build: the page had
  // been freed, and maestro died here; lldb-dap, 2026-12-18).
  terminal << (page_ != nullptr ? page_->summary() : closed_summary_) << '\n';
  MutexLock lock(mutex_);
  // Paused and never resumed: as a run stopped.
  return code_.value_or(130);
}

std::optional<MenuAction> BuildWindow::next() const {
  const std::optional<MenuAction> chosen = shell_.outcome();
  if (chosen == MenuAction::kQuit) return std::nullopt;
  return chosen;
}

void BuildWindow::stop() { ask(Request::kStop); }

void BuildWindow::pause() { ask(Request::kPause); }

void BuildWindow::resume() { ask(Request::kResume); }

void BuildWindow::copy_log() {
  MutexLock lock(mutex_);
  copy_asked_ = &LogCopy::copy;
}

void BuildWindow::copy_error() {
  MutexLock lock(mutex_);
  copy_asked_ = &LogCopy::copy_error;
}

void BuildWindow::copy_if_asked() {
  CopyOf copy = nullptr;
  std::filesystem::path log;
  {
    MutexLock lock(mutex_);
    copy = std::exchange(copy_asked_, nullptr);
    if (copy == nullptr || !first_) return;
    // Resume goes on in the same file: the first one's names it.
    log = first_->log;
  }
  std::string note = (copier_.*copy)(log);
  MutexLock lock(mutex_);
  inbox_.note = std::move(note);
}

void BuildWindow::background() {
  left_ = true;
  shell_.quit();
}

void BuildWindow::closed(std::string summary) {
  page_ = nullptr;
  closed_summary_ = std::move(summary);
}

void BuildWindow::ask(Request request) {
  MutexLock lock(mutex_);
  request_ = request;
}

std::int64_t BuildWindow::elapsed() const {
  return std::max<std::int64_t>(
      0, static_cast<std::int64_t>(std::time(nullptr) - start_));
}

void BuildWindow::act(Request request) {
  // What each request does, off the screen's thread (rule 11: a table of
  // plain function pointers).
  struct Action {
    Request request;
    void (*act)(BuildWindow& window);
  };
  static constexpr auto kActions = std::to_array<Action>({
      {.request = Request::kStop,
       .act = [](BuildWindow& window) { window.end_worker(false); }},
      {.request = Request::kPause,
       .act = [](BuildWindow& window) { window.end_worker(true); }},
      {.request = Request::kResume,
       .act = [](BuildWindow& window) { window.restart(); }},
  });
  const auto found = std::ranges::find(kActions, request, &Action::request);
  if (found != kActions.end()) found->act(*this);
}

void BuildWindow::end_worker(bool pausing) {
  // Stop and Pause both end the worker (its group; it undoes its boost); a
  // paused one keeps what it built, and its end isn't the run's.
  Front::Started run;
  {
    MutexLock lock(mutex_);
    if (!run_) return;
    run = *run_;
    paused_ = pausing;
  }
  source_.stop(run);
}

void BuildWindow::restart() {
  std::optional<Front::Started> paused;
  Front::Started first;
  {
    MutexLock lock(mutex_);
    if (!paused_ || !first_) return;
    paused = run_;
    first = *first_;
  }
  // The paused worker still ending: the new one waits for it, or the old
  // one's end would take the new one's pid file away.
  if (paused) {
    const auto until = std::chrono::steady_clock::now() + kPausedEnds;
    while (!source_.exited(paused->worker) &&
           std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(kReadEvery);
    }
  }
  std::expected<Front::Started, std::string> started = source_.restart(first);
  MutexLock lock(mutex_);
  paused_ = false;
  if (!started) {
    // Nothing runs: the run ends here, its reason its last line.
    run_.reset();
    code_ = 1;
    inbox_.lines.push_back(std::format("maestro: {}\n", started.error()));
    inbox_.ended = std::pair{elapsed(), 1};
    return;
  }
  run_ = *started;
}

void BuildWindow::read(const std::stop_token& stop) {
  std::optional<LogTail> tail;
  while (!stop.stop_requested()) {
    Request request = Request::kNone;
    {
      MutexLock lock(mutex_);
      request = std::exchange(request_, Request::kNone);
    }
    act(request);
    copy_if_asked();
    std::optional<Front::Started> run;
    {
      MutexLock lock(mutex_);
      run = run_;
    }
    std::vector<std::string> lines;
    std::optional<int> ended;
    if (run) {
      // Resume writes on the same log: one tail for the whole run.
      if (!tail) tail.emplace(run->log, run->offset);
      lines = tail->lines();
      ended = source_.exited(run->worker);
      // Its last lines, written before it ended.
      if (ended) std::ranges::move(tail->rest(), std::back_inserter(lines));
    }
    {
      MutexLock lock(mutex_);
      std::ranges::move(lines, std::back_inserter(inbox_.lines));
      inbox_.elapsed = elapsed();
      // Only the worker that ended: Resume may have started another.
      if (ended && run_ && run_->worker == run->worker) {
        run_.reset();
        if (!paused_) {
          code_ = *ended;
          inbox_.ended = std::pair{inbox_.elapsed, *ended};
        }
      }
    }
    // Before the loop runs, or after it, the inbox keeps it all.
    static_cast<void>(shell_.wake([this] { drain(); }));
    std::this_thread::sleep_for(kReadEvery);
  }
}

void BuildWindow::drain() {
  Inbox taken;
  {
    MutexLock lock(mutex_);
    Inbox next;
    next.elapsed = inbox_.elapsed;
    taken = std::exchange(inbox_, std::move(next));
  }
  if (taken.ended && menu_ != nullptr) {
    // Build goes back to this run, so the menu's first item is what runs it
    // once more: Build again, or Retry. After a failure Retry shows whether
    // or not the code changed: a download or a full disk fails too.
    menu_->set_previous(
        {.result = taken.ended->second == 0
                       ? BuildResult(BuildSucceeded{})
                       : BuildResult(BuildFailed{.code_changed = true})});
  }
  // The tab closed: the run had ended, nothing more to show.
  if (page_ == nullptr) return;
  for (const std::string& line : taken.lines) page_->append(line);
  page_->tick(taken.elapsed);
  if (taken.note) page_->note(*std::move(taken.note));
  if (taken.ended) page_->ended(taken.ended->first, taken.ended->second);
}

}  // namespace maestro
