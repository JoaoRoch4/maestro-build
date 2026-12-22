// SPDX-License-Identifier: BSD-3-Clause

#include "shell.h"

#include <PCH.h>

#include "keys.h"
#include "overloaded.h"
#include "runs.h"
#include "screenlook.h"

namespace maestro {

namespace {

// The keys the Shell takes before any page sees them.
static constexpr auto kShellKeys = std::to_array<Binding<ShellCommand>>({
    {Key::kEscape, GoBack{}},
    {Key::kCtrlC, AskExit{}},
});

// The second key after C-x, as Emacs binds them.
static constexpr auto kChordKeys = std::to_array<Binding<ShellCommand>>({
    {'o', OtherWindow{}},
    {'k', CloseTab{}},
    {'m', ToggleMenu{}},
    {Key::kRight, NextTab{}},
    {Key::kLeft, PreviousTab{}},
});

// The keys a page left alone at its edge: they cross to the other window.
static constexpr auto kEdgeKeys = std::to_array<Binding<ShellCommand>>({
    {Key::kRight, FocusTabs{}},
    {'d', FocusTabs{}},
    {'D', FocusTabs{}},
    {Key::kLeft, FocusMenu{}},
    {'a', FocusMenu{}},
    {'A', FocusMenu{}},
});

}  // namespace

/**
 * The one component the loop knows: every page's component is its child,
 * so FTXUI's focus (each parent's ActiveChild()) follows the Shell's.
 */
class Shell::View : public ftxui::ComponentBase, public MaestroBase {
 public:
  explicit View(Shell& shell) : shell_(shell) {}

  ftxui::Element OnRender() override { return shell_.render(); }
  bool OnEvent(ftxui::Event event) override { return shell_.on_event(event); }
  ftxui::Component ActiveChild() override {
    Page* page = shell_.focused_page();
    return page != nullptr ? page->component() : nullptr;
  }
  bool Focusable() const override { return true; }
  // A click took the focus (TakeFocus()): the window it is in gets the keys.
  void SetActiveChild(ftxui::ComponentBase* child) override {
    shell_.focus_child(child);
  }

 private:
  Shell& shell_;
};

ShellHooks ShellHooks::terminal() {
  return ShellHooks{
      .size = [] { return ftxui::Terminal::Size(); },
      .now = [] { return std::chrono::steady_clock::now(); },
      .build_running = [] { return false; },
      // A run left in the background, or another maestro's, in this
      // project's logs/ (the working folder).
      .other_run = [] { return Runs().running().has_value(); },
  };
}

Shell::Shell(ShellHooks hooks)
    : hooks_(std::move(hooks)),
      view_(std::make_shared<View>(*this)),
      // A frame: an event through the loop, which draws it.
      clock_([this] { return wake([] {}); }) {}

Shell::~Shell() {
  // The pages go before the view: their components leave it first.
  view_->DetachAllChildren();
}

// The pages.

void Shell::set_menu(std::unique_ptr<ListPage> menu) {
  view_->Add(menu->component());
  menus_.insert(menus_.begin(), std::move(menu));
}

void Shell::push_menu(std::unique_ptr<ListPage> submenu) {
  view_->Add(submenu->component());
  menus_.push_back(std::move(submenu));
  open_menu();
}

void Shell::open(std::unique_ptr<Page> tab) {
  if (focus_tab(tab->id())) return;
  view_->Add(tab->component());
  tabs_.push_back(std::move(tab));
  active_tab_ = tabs_.size() - 1;
  focus_ = Window::kTabs;
}

bool Shell::focus_tab(std::string_view id) {
  const auto found = std::ranges::find_if(
      tabs_, [id](const auto& open) { return open->id() == id; });
  if (found == tabs_.end()) return false;
  active_tab_ = static_cast<std::size_t>(found - tabs_.begin());
  focus_ = Window::kTabs;
  return true;
}

void Shell::show(std::unique_ptr<Modal> modal) {
  view_->Add(modal->component());
  modals_.push_back(std::move(modal));
}

void Shell::close_modal() {
  if (modals_.empty()) return;
  std::unique_ptr<Modal> top = std::move(modals_.back());
  modals_.pop_back();
  ftxui::Component component = top->component();
  bury(std::move(component), std::move(top));
}

void Shell::close_tab() {
  if (tabs_.empty() || !tabs_[active_tab_]->closable()) return;
  std::unique_ptr<Page> tab = std::move(tabs_[active_tab_]);
  tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(active_tab_));
  ftxui::Component component = tab->component();
  bury(std::move(component), std::move(tab));
  if (tabs_.empty()) {
    active_tab_ = 0;
    open_menu();
    return;
  }
  active_tab_ = std::min(active_tab_, tabs_.size() - 1);
}

void Shell::close_tab(std::size_t index) {
  if (index >= tabs_.size() || !tabs_[index]->closable()) return;
  // Another tab than the one shown: the one shown stays shown.
  const std::size_t shown = active_tab_;
  active_tab_ = index;
  close_tab();
  if (shown != index && !tabs_.empty()) {
    active_tab_ = shown > index ? shown - 1 : shown;
  }
}

void Shell::pop_menu() {
  // The main menu stays.
  if (menus_.size() <= 1) return;
  std::unique_ptr<ListPage> top = std::move(menus_.back());
  menus_.pop_back();
  ftxui::Component component = top->component();
  bury(std::move(component), std::move(top));
}

void Shell::bury(ftxui::Component component, std::unique_ptr<Page> page) {
  component->Detach();
  graveyard_.push_back(std::move(page));
}

void Shell::settle() { graveyard_.clear(); }

// What people and agents do.

void Shell::apply(const ShellCommand& command) {
  std::visit(Overloaded{
                 [this](const GoBack&) { back(); },
                 [this](const AskExit&) { ask_exit(); },
                 [this](const OtherWindow&) {
                   apply(focus_ == Window::kMenu ? ShellCommand{FocusTabs{}}
                                                 : ShellCommand{FocusMenu{}});
                 },
                 [this](const CloseTab&) { close_tab(); },
                 [this](const NextTab&) { step_tab(1); },
                 [this](const PreviousTab&) { step_tab(-1); },
                 [this](const ToggleMenu&) {
                   if (!menu_open_) {
                     open_menu();
                     return;
                   }
                   // Closed, it leaves the keys to the tabs.
                   set_menu_open(false);
                   focus_ = Window::kTabs;
                 },
                 [this](const FocusMenu&) { open_menu(); },
                 [this](const FocusTabs&) {
                   if (!tabs_.empty()) focus_ = Window::kTabs;
                 },
             },
             command);
}

void Shell::back() {
  // One step, the nearest first: the modal on top, the submenu, the tab.
  if (Modal* top = modal()) {
    top->dismiss();
    return;
  }
  if (menus_.size() > 1) {
    pop_menu();
    return;
  }
  open_menu();
}

void Shell::open_menu() {
  set_menu_open(true);
  focus_ = Window::kMenu;
}

void Shell::set_menu_open(bool open) {
  if (menu_open_ == open) return;
  menu_open_ = open;
  menu_slide_.start(open ? 1.0 : 0.0, kMenuSlide, now());
  // The first frame of the slide; the clock draws the rest.
  clock_.want(true);
}

int Shell::menu_width(std::chrono::steady_clock::time_point now) const {
  const double full = ScreenLayout::menu_width(size().dimx);
  return static_cast<int>(std::lround(full * menu_slide_.value(now)));
}

bool Shell::animate(std::chrono::steady_clock::time_point now) {
  // Every page asked, none skipped (no short-circuit).
  bool frames = menu_slide_.running(now);
  if (!menus_.empty()) frames = menu().animate(now) || frames;
  if (Page* tab = active_tab()) frames = tab->animate(now) || frames;
  clock_.want(frames);
  return frames;
}

void Shell::ask_exit() {
  // Ctrl+C again on Exit's modal leaves it as it is.
  if (Modal* top = modal(); top != nullptr && top->id() == "exit") return;
  show(std::make_unique<ExitModal>(*this));
}

void Shell::step_tab(std::ptrdiff_t by) {
  if (tabs_.empty()) return;
  const auto count = static_cast<std::ptrdiff_t>(tabs_.size());
  const std::ptrdiff_t at = static_cast<std::ptrdiff_t>(active_tab_) + by;
  active_tab_ = static_cast<std::size_t>(((at % count) + count) % count);
  focus_ = Window::kTabs;
}

namespace {

// What starts another run: these wait for any build that goes, here or in
// the background (the user, 2026-12-18: "corrige ele interomper a build ou
// iniciar duas builds por que clicou na aba build").
static constexpr auto kStartsRun =
    std::to_array<MenuAction>({MenuAction::kBuild, MenuAction::kAgain});

// Why an action waits, and what the message says.
struct Refusal {
  bool (*applies)(const Shell& shell, MenuAction action);
  std::string_view id;
  std::string_view title;
  std::array<std::string_view, 2> text;
};

static constexpr auto kRefusals = std::to_array<Refusal>({
    // The menu's actions start another run or take the terminal (Build,
    // Again, Tail, Stop, Usage): while the window's build goes (paused
    // too), they wait, and the window's own buttons say what can be done
    // meanwhile. Exit's OK (kQuit) stops the build, as its modal says.
    {.applies =
         [](const Shell& shell, MenuAction action) {
           return action != MenuAction::kQuit && shell.build_running();
         },
     .id = "build-running",
     .title = "A build runs",
     .text = {"The build's window has Stop, Pause (Resume) and Background.",
              "Background gives the terminal back; the build goes on."}},
    // A run left in the background, or another maestro's: one build at a
    // time on the same folders; Tail follows it and Stop ends it.
    {.applies =
         [](const Shell& shell, MenuAction action) {
           return std::ranges::contains(kStartsRun, action) &&
                  shell.other_run();
         },
     .id = "another-run",
     .title = "Another build runs",
     .text = {"A build started before still goes (in the background).",
              "Tail follows it and Stop ends it; then Build again."}},
});

}  // namespace

std::optional<std::size_t> Shell::refusal(MenuAction action) const {
  const auto found =
      std::ranges::find_if(kRefusals, [this, action](const Refusal& refusal) {
        return refusal.applies(*this, action);
      });
  if (found == kRefusals.end()) return std::nullopt;
  return static_cast<std::size_t>(found - kRefusals.begin());
}

bool Shell::refuses(MenuAction action) const {
  return refusal(action).has_value();
}

void Shell::finish(MenuAction action) {
  if (const std::optional<std::size_t> index = refusal(action)) {
    const Refusal& refusal = kRefusals[*index];
    show(std::make_unique<MessageModal>(
        *this, std::string(refusal.id), std::string(refusal.title),
        std::vector<std::string>(refusal.text.begin(), refusal.text.end())));
    return;
  }
  outcome_ = action;
  done_ = true;
  MutexLock lock(app_mutex_);
  if (app_ != nullptr) app_->Exit();
}

void Shell::quit() { finish(MenuAction::kQuit); }

void Shell::background() {
  if (!hooks_.background) {
    quit();
    return;
  }
  hooks_.background();
}

// What they see.

const ScreenLayout& Shell::layout() const {
  return ScreenLayout::for_size(size());
}

Window Shell::focus() const {
  return menu_focused() ? Window::kMenu : Window::kTabs;
}

bool Shell::menu_focused() const {
  return menu_open_ && (focus_ == Window::kMenu || tabs_.empty());
}

Page* Shell::focused_page() {
  if (Modal* top = modal()) return top;
  if (!menu_focused()) return active_tab();
  return menus_.empty() ? nullptr : &menu();
}

ListPage& Shell::menu() { return *menus_.back(); }

Modal* Shell::modal() {
  return modals_.empty() ? nullptr : modals_.back().get();
}

Page* Shell::active_tab() {
  return tabs_.empty() ? nullptr : tabs_[active_tab_].get();
}

std::vector<Page*> Shell::tabs() {
  std::vector<Page*> open;
  for (const auto& tab : tabs_) open.push_back(tab.get());
  return open;
}

// The loop.

ftxui::Component Shell::root() { return view_; }

std::optional<MenuAction> Shell::run(ftxui::App& app) {
  if (done_) return outcome_;
  {
    MutexLock lock(app_mutex_);
    app_ = &app;
  }
  app.Loop(root());
  MutexLock lock(app_mutex_);
  app_ = nullptr;
  return outcome_;
}

void Shell::post(std::function<void()> task) {
  {
    MutexLock lock(app_mutex_);
    if (app_ != nullptr) {
      app_->Post(std::move(task));
      return;
    }
  }
  // No loop: the caller is the only thread here.
  task();
}

bool Shell::wake(std::function<void()> task) {
  MutexLock lock(app_mutex_);
  if (app_ == nullptr) return false;
  app_->Post(std::move(task));
  // A task alone may not draw a frame; an event does.
  app_->PostEvent(ftxui::Event::Custom);
  return true;
}

// The View's.

ftxui::Element Shell::render() {
  const std::chrono::steady_clock::time_point at = now();
  animate(at);
  const ScreenLayout& shape = layout();
  // Too narrow for a column yet (sliding), the menu window is left out.
  const int menu_columns = menu_width(at);
  const bool menu_shown = menu_columns >= 2;
  Page* tab = active_tab();
  ShellFrame frame{
      .menu = menus_.empty() ? ftxui::text("") : menu().component()->Render(),
      .menu_title = menus_.empty() ? std::string() : menu().title(),
      .tab_bar = tab_bar(),
      .menu_toggle = menu_toggle(),
      .tab = tab != nullptr
                 ? tab->component()->Render()
                 : ftxui::paragraph("No tab open: the menu opens them.") |
                       ftxui::dim | ftxui::center,
      .status = status_line(),
      .menu_focused = menu_focused(),
      .menu_open = menu_shown,
      .menu_width = menu_columns,
  };
  // The theme's background under every cell, and its text color (the
  // user, 2026-12-12: "desenha o fundo tbm por deixar o do termux buga"): a
  // part with colors of its own keeps them over these. A theme that leaves
  // the terminal's background (Termux's) draws none.
  const UiTones& theme = ScreenLook::ui();
  const ftxui::Decorator back =
      theme.paints_back ? ftxui::bgcolor(ScreenLook::color(theme.back))
                        : ftxui::color(ScreenLook::color(theme.text));
  ftxui::Element screen = shape.compose(std::move(frame)) |
                          ftxui::color(ScreenLook::color(theme.text)) | back;
  if (Modal* top = modal()) {
    // clear_under empties the cells under the modal, the background then
    // goes back on them.
    screen = ftxui::dbox({
        std::move(screen),
        top->component()->Render() | back | ftxui::clear_under | ftxui::center,
    });
  }
  return screen;
}

bool Shell::on_event(ftxui::Event event) {
  // Whatever the last event closed has finished running.
  settle();
  if (event.is_mouse()) return on_mouse(event);

  const std::optional<KeyPress> press = press_of(event);
  if (press && chord_) {
    // C-x's second key; an unbound one only ends the chord.
    chord_ = false;
    if (auto command = lookup(kChordKeys, *press)) apply(*command);
    return true;
  }
  if (press && *press == KeyPress{Key::kCtrlX}) {
    chord_ = true;
    return true;
  }
  if (press) {
    if (auto command = lookup(kShellKeys, *press)) {
      apply(*command);
      return true;
    }
  }

  Page* page = focused_page();
  if (page != nullptr && page->component()->OnEvent(event)) return true;
  // Left alone at the page's edge: to the other window (not from a modal).
  if (press && modal() == nullptr) {
    if (auto command = lookup(kEdgeKeys, *press)) {
      apply(*command);
      return true;
    }
  }
  return false;
}

bool Shell::on_mouse(ftxui::Event event) {
  if (Modal* top = modal()) return top->component()->OnEvent(event);

  const ftxui::Mouse& mouse = event.mouse();
  const bool pressed = mouse.button == ftxui::Mouse::Left &&
                       mouse.motion == ftxui::Mouse::Pressed;
  if (pressed && toggle_box_.Contain(mouse.x, mouse.y)) {
    apply(ToggleMenu{});
    return true;
  }
  // A tab's ❌ before its title: the two never overlap, but the ❌ wins.
  for (std::size_t i = 0; pressed && i < close_boxes_.size(); ++i) {
    if (!close_boxes_[i].Contain(mouse.x, mouse.y)) continue;
    close_tab(i);
    return true;
  }
  for (std::size_t i = 0; pressed && i < title_boxes_.size(); ++i) {
    if (!title_boxes_[i].Contain(mouse.x, mouse.y)) continue;
    active_tab_ = i;
    focus_ = Window::kTabs;
    return true;
  }

  // The windows on the screen: the menu, when open, and the tab.
  ftxui::Components shown;
  if (!menus_.empty() && menu_open_) shown.push_back(menu().component());
  if (Page* tab = active_tab()) shown.push_back(tab->component());
  return std::ranges::any_of(shown, [&event](const ftxui::Component& window) {
    return window->OnEvent(event);
  });
}

void Shell::focus_child(const ftxui::ComponentBase* child) {
  if (!menus_.empty() && menu().component().get() == child) {
    open_menu();
    return;
  }
  for (std::size_t i = 0; i < tabs_.size(); ++i) {
    if (tabs_[i]->component().get() != child) continue;
    active_tab_ = i;
    focus_ = Window::kTabs;
    return;
  }
}

ftxui::Element Shell::tab_bar() {
  // The boxes are filled as the frame is drawn (reflect): sized first, so
  // none moves while it draws.
  title_boxes_.assign(tabs_.size(), ftxui::Box{});
  // Empty boxes (min above max) for the tabs without a ❌: no touch lands.
  close_boxes_.assign(
      tabs_.size(), ftxui::Box{.x_min = 1, .x_max = 0, .y_min = 1, .y_max = 0});

  ftxui::Elements cells;
  for (std::size_t i = 0; i < tabs_.size(); ++i) {
    const bool active = i == active_tab_;
    const bool keyed = !menu_focused();
    cells.push_back(ScreenLook::tab(tabs_[i]->title(), active, keyed) |
                    ftxui::reflect(title_boxes_[i]));
    // The ❌ right after the title, on each tab that may close (the user,
    // 2026-12-10: "Coloca um ❌ ... do lado das abas para fechar").
    if (tabs_[i]->closable()) {
      cells.push_back(ftxui::text(std::string(kCloseMark)) |
                      ftxui::reflect(close_boxes_[i]));
      cells.push_back(ftxui::text(" "));
    }
  }
  if (cells.empty()) {
    cells.push_back(ftxui::text(" no tab open ") | ScreenLook::hint());
  }
  return ftxui::hbox(std::move(cells));
}

ftxui::Element Shell::menu_toggle() {
  // ◀ closes the menu window, ▶ opens it; a cell of its own each side, so
  // a finger finds it.
  return ftxui::text(menu_open_ ? " ◀ " : " ▶ ") | ftxui::bold |
         ftxui::color(ScreenLook::color(ScreenLook::ui().key)) |
         ftxui::reflect(toggle_box_);
}

ftxui::Element Shell::status_line() const {
  if (chord_) {
    return ScreenLook::keys(
        "C-x- o other window · k close tab · m menu · ←→ tabs");
  }
  return ScreenLook::keys(keys_hint(size().dimx));
}

std::string_view Shell::keys_hint(int width) {
  // From the whole words to the short ones, the first that fits: in the
  // phone's split window the long one ran off the screen (2026-12-10).
  static constexpr auto kKeyHints = std::to_array<std::string_view>({
      "Esc back · Ctrl+C exit · C-x o other window · C-x k close tab · "
      "C-x m menu · C-x ←→ tabs",
      "Esc back · C-c exit · C-x o/k/m/←→",
  });
  const auto fits =
      std::ranges::find_if(kKeyHints, [width](std::string_view hint) {
        return static_cast<int>(ftxui::string_width(std::string(hint))) <=
               width;
      });
  return fits != kKeyHints.end() ? *fits : kKeyHints.back();
}

}  // namespace maestro
