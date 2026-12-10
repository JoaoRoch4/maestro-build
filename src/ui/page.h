// SPDX-License-Identifier: BSD-3-Clause

// The root of the interface's pages (the user, 2026-12-06, AutorTodo.md:
// "classes virtuais e hierarquias de classe que definem um modelo padrão e
// não cada janela ter o seu próprio código", "quando criar uma nova aba for
// só chamar uma classe que já existe"). Everything that fills a window, a
// tab or a modal is a Page; the Shell (shell.h) arranges them.
//
// The hierarchy, as it stands in the skeleton:
//
//   Page                     id, title, the FTXUI component, the controls
//   ├── ListPage             a list of buttons (listpage.h)
//   │   ├── SubMenu          a list given whole (Cleaner, Exec, Presets…)
//   │   ├── MainMenu         the main menu (mainmenu.h)
//   │   └── HelpPage         Help's index, each entry a tab
//   ├── ScrollPage           lines that scroll (scrollpage.h)
//   │   ├── TextPage         fixed text (About, Help's pages, "later" tabs)
//   │   └── LogPage          a log that grows without stealing the scroll
//   ├── BuildConfigPage      the build's options (buildconfig.h)
//   └── Modal                a window over the others (modal.h)
//       ├── MessageModal     text and OK
//       ├── ConfirmModal     text, OK and Cancel
//       ├── ExitModal        Exit, with a cooldown while a build runs
//       ├── TextModal        scrollable text (About)
//       └── CustomBuildModal the build's words, typed or clicked

#ifndef MAESTRO_PAGE_H
#define MAESTRO_PAGE_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"

namespace maestro {

/**
 * A button a person presses and an agent can press by its id (AgentControl).
 * label is what the screen shows now; press does what the button does.
 */
struct Control {
  std::string id;
  std::string label;
  std::function<void()> press;
};

/**
 * Anything that fills a window, a tab or a modal. A subclass says what it
 * shows (make()); the Shell adopts the component and decides who has the
 * keys. Pages live on the UI thread: only it calls them (Shell::post() is
 * the way in from another).
 */
class Page : public MaestroBase {
 public:
  Page(std::string id, std::string title);
  Page(const Page&) = delete;
  Page& operator=(const Page&) = delete;
  virtual ~Page() = default;

  /** The stable name agents use ("build-config"); unique among tabs. */
  [[nodiscard]] const std::string& id() const MAESTRO_LIFETIMEBOUND {
    return id_;
  }
  /** What the tab bar, the menu window or the modal's frame shows. */
  [[nodiscard]] virtual std::string title() const { return title_; }
  /** Whether the user may close it (C-x k); the main menu can't be. */
  [[nodiscard]] virtual bool closable() const { return true; }

  /** The FTXUI component, made by make() on the first call. */
  ftxui::Component component();

  /**
   * The buttons on it now, for agents (AgentControl::press()); none by
   * default.
   */
  virtual std::vector<Control> controls() { return {}; }

  /**
   * One frame of an animation, at now (the Shell's clock), on the UI thread,
   * before the frame is drawn; the Shell calls it on the active tab and on
   * the menu at every frame. Whether the page still wants frames: while
   * any page or the Shell says yes, the FrameClock draws 60 a second
   * (frameclock.h); none by default.
   */
  virtual bool animate(std::chrono::steady_clock::time_point now) {
    static_cast<void>(now);
    return false;
  }

 protected:
  /** The page's component: called once. */
  virtual ftxui::Component make() = 0;

 private:
  std::string id_;
  std::string title_;
  ftxui::Component component_;
};

}  // namespace maestro

#endif  // MAESTRO_PAGE_H
