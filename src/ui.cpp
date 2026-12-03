// SPDX-License-Identifier: BSD-3-Clause

#include "ui.h"

#include <PCH.h>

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
    std::scoped_lock lock(mutex_);
    if (app_ != nullptr) app_->PostEvent(ftxui::Event::Escape);
  }
  if (asker_.joinable()) asker_.join();
  if (animator_.joinable()) animator_.join();
  std::scoped_lock lock(mutex_);
  for (auto& question : questions_) question->answer.set_value(std::nullopt);
  questions_.clear();
  handed_over_ = false;
  asking_ = false;
  clear_line();
  flush_pending();
  if (animated_) indicators::show_console_cursor(true);
  std::fflush(stdout);
}

void TerminalUi::say(const std::string& line) {
  std::scoped_lock lock(mutex_);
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
  std::scoped_lock lock(mutex_);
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
  auto question = std::make_unique<Question>();
  question->title = title;
  question->options = options;
  auto answer = question->answer.get_future();
  if (!interactive_ || options.empty()) {
    question->answer.set_value(std::nullopt);
    return answer;
  }
  std::scoped_lock lock(mutex_);
  questions_.push_back(std::move(question));
  wake_.notify_all();
  return answer;
}

void TerminalUi::hand_over() {
  std::unique_lock lock(mutex_);
  wake_.wait(lock, [this] { return !asking_; });
  handed_over_ = true;
  clear_line();
  if (animated_) indicators::show_console_cursor(true);
  std::fflush(stdout);
}

void TerminalUi::take_back() {
  std::scoped_lock lock(mutex_);
  handed_over_ = false;
  flush_pending();
  draw_line();
  std::fflush(stdout);
  wake_.notify_all();
}

void TerminalUi::animate(const std::stop_token& stop) {
  std::unique_lock lock(mutex_);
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
  std::unique_lock lock(mutex_);
  while (true) {
    // Not while a program reads the keys.
    wake_.wait(lock, stop,
               [this] { return !questions_.empty() && !handed_over_; });
    if (stop.stop_requested()) return;
    std::unique_ptr<Question> question = std::move(questions_.front());
    questions_.pop_front();
    asking_ = true;
    clear_line();
    std::fflush(stdout);
    lock.unlock();
    const std::optional<std::size_t> answer = run_question(*question);
    lock.lock();
    asking_ = false;
    flush_pending();
    draw_line();
    std::fflush(stdout);
    wake_.notify_all();
    question->answer.set_value(answer);
  }
}

std::optional<std::size_t> TerminalUi::run_question(const Question& question) {
  auto app = ftxui::App::FitComponent();
  // Ctrl+C answers nothing, as Esc does, instead of ending maestro.
  app.ForceHandleCtrlC(false);
  std::optional<std::size_t> chosen;
  ftxui::Components buttons;
  for (std::size_t i = 0; i < question.options.size(); ++i) {
    buttons.push_back(ftxui::Button(
        question.options[i],
        [&app, &chosen, i] {
          chosen = i;
          app.Exit();
        },
        ftxui::ButtonOption::Ascii()));
  }
  ftxui::Component list = ftxui::Container::Vertical(buttons);
  ftxui::Component view = ftxui::Renderer(list, [&question, list] {
    return ftxui::vbox({
               ftxui::paragraph(question.title) | ftxui::bold,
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
  {
    std::scoped_lock lock(mutex_);
    app_ = &app;
  }
  app.Loop(view);
  std::scoped_lock lock(mutex_);
  app_ = nullptr;
  return chosen;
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
  std::scoped_lock lock(mutex_);
  lines_.push_back(line);
}

void ScriptedUi::status(const std::string& text) {
  std::scoped_lock lock(mutex_);
  if (!text.empty()) lines_.push_back("status: " + text);
}

std::future<std::optional<std::size_t>> ScriptedUi::ask(
    const std::string& title, const std::vector<std::string>& options) {
  std::promise<std::optional<std::size_t>> answer;
  {
    std::scoped_lock lock(mutex_);
    questions_.push_back(title);
  }
  std::optional<std::size_t> chosen;
  if (answer_) chosen = answer_(title);
  if (chosen && *chosen >= options.size()) chosen.reset();
  answer.set_value(chosen);
  return answer.get_future();
}

std::vector<std::string> ScriptedUi::lines() const {
  std::scoped_lock lock(mutex_);
  return lines_;
}

std::vector<std::string> ScriptedUi::questions() const {
  std::scoped_lock lock(mutex_);
  return questions_;
}

}  // namespace maestro
