// SPDX-License-Identifier: BSD-3-Clause

#include "ui.h"

#include <PCH.h>

#include "menu.h"

namespace maestro {

namespace {

using std::chrono::steady_clock;

// indicators' spinner frames, one every 100 ms.
constexpr auto kFrames = std::to_array<std::string_view>(
    {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"});
constexpr auto kFrameTime = std::chrono::milliseconds(100);

// The line's start, cleared to its end.
constexpr std::string_view kClearLine = "\r\033[2K";

}  // namespace

TerminalUi::TerminalUi()
    : interactive_(isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1),
      animated_(isatty(STDOUT_FILENO) == 1) {
  if (animated_) {
    animator_ =
        std::jthread([this](const std::stop_token& stop) { animate(stop); });
  }
  if (interactive_) {
    asker_ = std::jthread(
        [this](const std::stop_token& stop) { answer_questions(stop); });
  }
}

TerminalUi::~TerminalUi() {
  animator_.request_stop();
  asker_.request_stop();
  {
    // A menu on the screen goes as Esc would take it (PostEvent is the
    // thread-safe way into its loop).
    MutexLock lock(mutex_);
    if (app_ != nullptr) app_->PostEvent(ftxui::Event::Escape);
  }
  if (asker_.joinable()) asker_.join();
  if (animator_.joinable()) animator_.join();
  MutexLock lock(mutex_);
  for (Screen& screen : screens_) screen.drop();
  screens_.clear();
  handed_over_ = false;
  asking_ = false;
  clear_line();
  flush_pending();
  if (animated_) indicators::show_console_cursor(true);
  std::fflush(stdout);
}

void TerminalUi::say(const std::string& line) {
  MutexLock lock(mutex_);
  if (asking_ || handed_over_) {
    pending_.push_back(line);
    return;
  }
  clear_line();
  std::fputs(line.c_str(), stdout);
  std::fputc('\n', stdout);
  draw_line();
  std::fflush(stdout);
}

void TerminalUi::status(const std::string& text) {
  MutexLock lock(mutex_);
  if (text == status_) return;
  if (status_.empty()) since_ = steady_clock::now();
  status_ = text;
  if (!animated_) {
    // A log reads it as a line, once.
    if (!text.empty()) std::println("maestro: {}", text);
    std::fflush(stdout);
    return;
  }
  if (text.empty()) {
    clear_line();
    indicators::show_console_cursor(true);
  } else {
    draw_line();
  }
  std::fflush(stdout);
}

std::future<std::optional<std::size_t>> TerminalUi::ask(
    const std::string& title, const std::vector<std::string>& options) {
  auto answer = std::make_shared<std::promise<std::optional<std::size_t>>>();
  auto future = answer->get_future();
  if (!interactive_ || options.empty()) {
    answer->set_value(std::nullopt);
    return future;
  }
  Screen screen{
      .run = [this, answer, title,
              options] { answer->set_value(run_question(title, options)); },
      .drop = [answer] { answer->set_value(std::nullopt); },
  };
  MutexLock lock(mutex_);
  screens_.push_back(std::move(screen));
  wake_.notify_all();
  return future;
}

std::future<std::optional<MenuAction>> TerminalUi::menu(MenuModel& model) {
  auto answer = std::make_shared<std::promise<std::optional<MenuAction>>>();
  auto future = answer->get_future();
  if (!interactive_) {
    answer->set_value(std::nullopt);
    return future;
  }
  Screen screen{
      .run =
          [this, answer, &model] {
            answer->set_value(
                run_menu(model, [this](ftxui::App* app) { attach(app); }));
          },
      .drop = [answer] { answer->set_value(std::nullopt); },
  };
  MutexLock lock(mutex_);
  screens_.push_back(std::move(screen));
  wake_.notify_all();
  return future;
}

void TerminalUi::hand_over() {
  MutexLock lock(mutex_);
  // The wait calls it with the lock held (MutexLock is relockable).
  wake_.wait(lock, [this]() MAESTRO_REQUIRES(mutex_) { return !asking_; });
  handed_over_ = true;
  clear_line();
  if (animated_) indicators::show_console_cursor(true);
  std::fflush(stdout);
}

void TerminalUi::take_back() {
  MutexLock lock(mutex_);
  handed_over_ = false;
  flush_pending();
  draw_line();
  std::fflush(stdout);
  wake_.notify_all();
}

void TerminalUi::animate(const std::stop_token& stop) {
  MutexLock lock(mutex_);
  while (!stop.stop_requested()) {
    // Woken only by the stop: the frames keep their pace.
    wake_.wait_for(lock, stop, kFrameTime, [] { return false; });
    if (!drawing()) continue;
    ++frame_;
    draw_line();
    std::fflush(stdout);
  }
}

void TerminalUi::answer_questions(const std::stop_token& stop) {
  MutexLock lock(mutex_);
  while (true) {
    // Not while a program reads the keys. The wait calls it with the lock
    // held.
    wake_.wait(lock, stop, [this]() MAESTRO_REQUIRES(mutex_) {
      return !screens_.empty() && !handed_over_;
    });
    if (stop.stop_requested()) return;
    Screen screen = std::move(screens_.front());
    screens_.pop_front();
    asking_ = true;
    clear_line();
    std::fflush(stdout);
    lock.unlock();
    // The answer is set inside: the asker may read it (and go on) at once.
    try {
      screen.run();
    } catch (...) {
      // A promise left without a value would throw broken_promise at the
      // asker; FTXUI failing is "no answer".
      try {
        screen.drop();
      } catch (const std::future_error&) {
        // It had its value already.
      }
    }
    lock.lock();
    asking_ = false;
    flush_pending();
    draw_line();
    std::fflush(stdout);
    wake_.notify_all();
  }
}

std::optional<std::size_t> TerminalUi::run_question(
    const std::string& title, const std::vector<std::string>& options) {
  auto app = ftxui::App::FitComponent();
  // Ctrl+C answers nothing, as Esc does, instead of ending maestro.
  app.ForceHandleCtrlC(false);
  std::optional<std::size_t> chosen;
  ftxui::Components buttons;
  for (std::size_t i = 0; i < options.size(); ++i) {
    buttons.push_back(ftxui::Button(
        options[i],
        [&app, &chosen, i] {
          chosen = i;
          app.Exit();
        },
        ftxui::ButtonOption::Ascii()));
  }
  ftxui::Component list = ftxui::Container::Vertical(buttons);
  ftxui::Component view = ftxui::Renderer(list, [&title, list] {
    return ftxui::vbox({
               ftxui::paragraph(title) | ftxui::bold,
               ftxui::separator(),
               list->Render(),
               ftxui::text("Esc: none of these") | ftxui::dim,
           }) |
           ftxui::border;
  });
  view |= ftxui::CatchEvent([&app](const ftxui::Event& event) {
    if (event == ftxui::Event::Escape || event == ftxui::Event::CtrlC) {
      app.Exit();
      return true;
    }
    return false;
  });
  attach(&app);
  app.Loop(view);
  attach(nullptr);
  return chosen;
}

void TerminalUi::attach(ftxui::App* app) {
  MutexLock lock(mutex_);
  app_ = app;
  // The destructor asked to stop before the loop started: it goes at once.
  if (app_ != nullptr && asker_.get_stop_token().stop_requested()) {
    app_->PostEvent(ftxui::Event::Escape);
  }
}

bool TerminalUi::drawing() const {
  return animated_ && !status_.empty() && !asking_ && !handed_over_;
}

void TerminalUi::clear_line() {
  if (!drawn_) return;
  std::fwrite(kClearLine.data(), 1, kClearLine.size(), stdout);
  drawn_ = false;
}

void TerminalUi::draw_line() {
  if (!drawing()) return;
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
      steady_clock::now() - since_);
  if (!drawn_) indicators::show_console_cursor(false);
  std::print("{}{} {} ({})", kClearLine, kFrames[frame_ % kFrames.size()],
             status_, seconds);
  drawn_ = true;
}

void TerminalUi::flush_pending() {
  if (pending_.empty()) return;
  clear_line();
  for (const std::string& line : pending_) {
    std::fputs(line.c_str(), stdout);
    std::fputc('\n', stdout);
  }
  pending_.clear();
}

void ScriptedUi::say(const std::string& line) {
  MutexLock lock(mutex_);
  lines_.push_back(line);
}

void ScriptedUi::status(const std::string& text) {
  MutexLock lock(mutex_);
  if (!text.empty()) lines_.push_back("status: " + text);
}

std::future<std::optional<std::size_t>> ScriptedUi::ask(
    const std::string& title, const std::vector<std::string>& options) {
  std::promise<std::optional<std::size_t>> answer;
  {
    MutexLock lock(mutex_);
    questions_.push_back(title);
  }
  std::optional<std::size_t> chosen;
  if (answer_) chosen = answer_(title);
  if (chosen && *chosen >= options.size()) chosen.reset();
  answer.set_value(chosen);
  return answer.get_future();
}

std::future<std::optional<MenuAction>> ScriptedUi::menu(MenuModel& model) {
  std::promise<std::optional<MenuAction>> answer;
  {
    MutexLock lock(mutex_);
    questions_.emplace_back("menu");
  }
  answer.set_value(menu_answer_ ? menu_answer_(model) : std::nullopt);
  return answer.get_future();
}

void ScriptedUi::hand_over() {
  MutexLock lock(mutex_);
  taken_ = true;
}

void ScriptedUi::take_back() {
  MutexLock lock(mutex_);
  if (taken_) ++handed_over_;
  taken_ = false;
}

int ScriptedUi::handed_over() const {
  MutexLock lock(mutex_);
  return handed_over_;
}

std::vector<std::string> ScriptedUi::lines() const {
  MutexLock lock(mutex_);
  return lines_;
}

std::vector<std::string> ScriptedUi::questions() const {
  MutexLock lock(mutex_);
  return questions_;
}

}  // namespace maestro
