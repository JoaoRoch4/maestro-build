// SPDX-License-Identifier: BSD-3-Clause

#include "mainmenu.h"

#include <PCH.h>

#include "buildconfig.h"
#include "buildpage.h"
#include "custombuild.h"
#include "modal.h"
#include "optionspage.h"
#include "overloaded.h"
#include "project.h"
#include "projectspage.h"
#include "scrollpage.h"
#include "settings.h"
#include "shell.h"
#include "snakepage.h"

namespace maestro {

namespace {

// How an item opens what it opens, as AutorTodo.md tags each one.
enum class ItemKind { kTab, kModal, kSubmenu, kExec };

std::string kind_name(ItemKind kind) {
  switch (kind) {
    case ItemKind::kTab:
      return "tab";
    case ItemKind::kModal:
      return "modal";
    case ItemKind::kSubmenu:
      return "submenu";
    case ItemKind::kExec:
      return "exec";
  }
  return "exec";
}

// The submenus still to come, and their choices.
static constexpr auto kCleanerChoices = std::to_array<MenuChoice>({
    {"cleaner-build", "Current build"},
    {"cleaner-vcpkg", "vcpkg"},
    {"cleaner-junk", "Junk"},
    {"cleaner-all", "Everything"},
});
static constexpr auto kPresetChoices = std::to_array<MenuChoice>({
    {"presets-new", "New preset (made in Build Config)"},
});
static constexpr auto kRepoChoices = std::to_array<MenuChoice>({
    {"repo-push-local", "Commit here (push-local)"},
    {"repo-push-cloud", "Commit and push (push-cloud)"},
    {"repo-force", "Push over GitHub's (--FORCE)"},
});

// Exec's choices: Tail and Stop run maestro's words today; the others are
// to come.
struct ExecRow {
  std::string_view id;
  std::string_view label;
  std::optional<MenuAction> action;
  std::string_view later;
};

static constexpr auto kExecRows = std::to_array<ExecRow>({
    {"exec-tail", "Tail", MenuAction::kTail, ""},
    {"exec-stop", "Stop", MenuAction::kStop, ""},
    {"exec-pause", "Pause", std::nullopt,
     "Pauses the running build, and goes on with it later."},
    {"exec-retry", "Retry", std::nullopt,
     "The last build again, after a failure."},
    {"exec-append", "Append", std::nullopt,
     "Adds a step to the build running."},
    {"exec-kill", "Kill every subprocess and daemon", std::nullopt,
     "Ends every process the build started (Gradle's and Kotlin's daemons, "
     "vcpkg, cmake, ninja, clang...), even those a closed terminal left "
     "behind."},
});

// The Self tab's items: `maestro self` and its words (the user, 2026-12-10:
// "Adicione uma aba e as funçoes do maestro self e integralas no proprio
// console"), each run in the build's window.
struct SelfRow {
  std::string_view id;
  std::string_view label;
  MenuAction action;
};

static constexpr auto kSelfRows = std::to_array<SelfRow>({
    {"self-build", "Self: rebuild maestro and open the new one",
     MenuAction::kSelf},
    {"self-test", "Self test: its tests first, then the same",
     MenuAction::kSelfTest},
    {"self-proot", "Self proot-fedora: the proot's maestro (aarch64, glibc)",
     MenuAction::kSelfProot},
    {"self-proot-test", "Self proot-fedora test: its tests first",
     MenuAction::kSelfProotTest},
});

// The keys, as Help's Keys tab lists them.
std::vector<std::string> key_lines() {
  return {
      "Arrows, or W A S D in a list: move.",
      "Tab and Shift+Tab: the next and the previous button.",
      "Enter, a touch or a click: press.",
      "Esc: back (a modal closes, a submenu goes, the keys go to the menu).",
      "Ctrl+C: Exit's window; maestro never ends at once.",
      "C-x o: the other window (menu, tabs).",
      "C-x k: close the tab.",
      "C-x ← and C-x →: the previous and the next tab.",
      "In a text: PageUp, PageDown, Home, End and the wheel scroll.",
  };
}

}  // namespace

// One item: what it says, how it opens, and either what it does (press) or,
// for one still to come, what it will be (later, and a submenu's choices).
struct MainMenu::Row {
  std::string_view id;
  std::string_view label;
  ItemKind kind;
  std::string_view later;
  std::span<const MenuChoice> choices = {};
  void (*press)(MainMenu&) = nullptr;
  // What it says now, when that changes (Docs (running)); none: label.
  std::string (*label_now)(const MainMenu&) = nullptr;
  // Whether it is on the list now; none: always.
  bool (*shown)(const MainMenu&) = nullptr;
};

MainMenu::MainMenu(Shell& shell, MenuModel& model, PreviousBuild previous,
                   DocsControl* docs)
    : ListPage("main-menu", "maestro"),
      shell_(shell),
      model_(model),
      previous_(previous),
      docs_(docs) {}

std::optional<std::string> MainMenu::again_label(
    const PreviousBuild& previous) {
  // Settings changed: the last build isn't the one they would run.
  if (previous.config_changed) return std::nullopt;
  return std::visit(
      Overloaded{
          [](const NoBuild&) -> std::optional<std::string> {
            return std::nullopt;
          },
          [](const BuildSucceeded&) -> std::optional<std::string> {
            return "Build again";
          },
          [](const BuildFailed& failed) -> std::optional<std::string> {
            if (!failed.code_changed) return std::nullopt;
            return "Retry";
          },
      },
      previous.result);
}

std::vector<ListItem> MainMenu::items() {
  // AutorTodo.md's list, in its order (the first item, Build again or
  // Retry, is made below: its label changes).
  static constexpr auto kRows = std::to_array<Row>({
      {"build",
       "Build",
       ItemKind::kExec,
       "",
       {},
       [](MainMenu& menu) { menu.build(); }},
      {"projects",
       "Projects",
       ItemKind::kTab,
       "",
       {},
       [](MainMenu& menu) { menu.projects(); }},
      {"build-config",
       "Build Config",
       ItemKind::kTab,
       "",
       {},
       [](MainMenu& menu) { menu.build_config(); }},
      {"custom-build",
       "Custom Build",
       ItemKind::kModal,
       "",
       {},
       [](MainMenu& menu) { menu.custom_build(); }},
      {"cleaner", "Cleaner", ItemKind::kSubmenu,
       "Cleans the current build, vcpkg's, the junk, or everything.",
       kCleanerChoices},
      {"exec",
       "Exec",
       ItemKind::kSubmenu,
       "",
       {},
       [](MainMenu& menu) { menu.exec(); }},
      {"self",
       "Self",
       ItemKind::kTab,
       "",
       {},
       [](MainMenu& menu) { menu.self(); }},
      {"background",
       "Background",
       ItemKind::kExec,
       "",
       {},
       [](MainMenu& menu) { menu.shell_.background(); }},
      {"presets", "Presets", ItemKind::kSubmenu,
       "The build's presets, made in Build Config.", kPresetChoices},
      {"process", "Process", ItemKind::kTab,
       "Every process and daemon the build started (the JVM, Gradle, cmake, "
       "clang, ninja, Java, Python...), tracked with its handle: Exec kills "
       "them all, and Exit too, so nothing is left eating the phone's memory."},
      {"adb", "Adb", ItemKind::kTab,
       "The phone through adb: what the archived PhoneProject did, continued "
       "here."},
      {"repo", "Repo", ItemKind::kSubmenu,
       "The project's repository against GitHub: what changed here and what "
       "is only there. The cloud build (maestro bc) starts here.",
       kRepoChoices},
      {"gh", "Gh", ItemKind::kTab,
       "gh's version against the newest, GitHub's branch against this one, "
       "and the branch's last runs (maestro gh)."},
      {"apk", "Apk", ItemKind::kTab,
       "Editing an APK: apkmod's Python, ported to C++ and continued here."},
      {"editor", "Editor", ItemKind::kTab,
       "An editor like micro, with a side bar like Kate's."},
      {"files", "Files", ItemKind::kTab,
       "Files like yazi and ranger; a file opens in the Editor."},
      {"mcp", "Mcp", ItemKind::kTab,
       "Every MCP server, turned on and off by hand, its settings, its log, "
       "who is connected and where; agents get an interface of their own."},
      {"vcpkg", "Vcpkg", ItemKind::kTab, "A vcpkg GUI."},
      {"options",
       "Options",
       ItemKind::kTab,
       "",
       {},
       [](MainMenu& menu) { menu.options(); }},
      {"snake",
       "Snake",
       ItemKind::kTab,
       "",
       {},
       [](MainMenu& menu) { menu.snake(); }},
      {"docs",
       "Docs",
       ItemKind::kExec,
       "",
       {},
       [](MainMenu& menu) { menu.docs(); },
       [](const MainMenu& menu) { return menu.docs_label(); },
       [](const MainMenu& menu) { return menu.docs_ != nullptr; }},
      {"help",
       "Help",
       ItemKind::kTab,
       "",
       {},
       [](MainMenu& menu) { menu.help(); }},
      {"about",
       "About",
       ItemKind::kModal,
       "",
       {},
       [](MainMenu& menu) { menu.about(); }},
      {"exit",
       "Exit",
       ItemKind::kModal,
       "",
       {},
       [](MainMenu& menu) { menu.shell_.apply(AskExit{}); }},
  });

  std::vector<ListItem> items;
  items.push_back(ListItem{
      .id = "again",
      .label = [this] { return again_label(previous_).value_or(""); },
      .kind = kind_name(ItemKind::kExec),
      .shown = [this] { return again_label(previous_).has_value(); },
      .press = [this] { shell_.finish(MenuAction::kAgain); },
  });
  for (const Row& row : kRows) {
    items.push_back(ListItem{
        .id = std::string(row.id),
        .label =
            [this, &row] {
              return row.label_now == nullptr ? std::string(row.label)
                                              : row.label_now(*this);
            },
        .kind = kind_name(row.kind),
        .shown = [this,
                  &row] { return row.shown == nullptr || row.shown(*this); },
        .press =
            [this, &row] {
              if (row.press == nullptr) {
                open_later(row);
                return;
              }
              row.press(*this);
            },
    });
  }
  return items;
}

void MainMenu::open_later(const Row& row) {
  switch (row.kind) {
    case ItemKind::kTab:
      later_tab(row.id, row.label, row.later);
      return;
    case ItemKind::kSubmenu:
      later_submenu(row.id, row.label, row.choices, row.later);
      return;
    case ItemKind::kModal:
    case ItemKind::kExec:
      later_modal(row.id, row.label, row.later);
      return;
  }
}

void MainMenu::build() {
  // With the build's window here, building, paused or ended, Build only goes
  // back to it (the user, 2026-12-22: "quando você clica na aba Build, era só
  // para ela retornar para a janela de Build ... acabou"). Build again, or
  // Retry, runs it once more.
  if (shell_.focus_tab(BuildPage::kId)) return;
  // One that runs outside this maestro's windows: its window, opened.
  if (shell_.other_run()) {
    shell_.finish(MenuAction::kWindow);
    return;
  }
  // A build that can't run says why instead of starting.
  if (auto problem = model_.problem()) {
    shell_.show(std::make_unique<MessageModal>(
        shell_, "build-problem", "Build",
        std::vector<std::string>{*problem, "Build Config sets the options."}));
    return;
  }
  shell_.finish(MenuAction::kBuild);
}

void MainMenu::build_config() {
  shell_.open(std::make_unique<BuildConfigPage>(shell_, model_));
}

void MainMenu::custom_build() {
  shell_.show(std::make_unique<CustomBuildModal>(shell_, model_));
}

void MainMenu::exec() {
  std::vector<ListItem> items;
  for (const ExecRow& row : kExecRows) {
    std::function<void()> press = [this, &row] {
      if (row.action) {
        shell_.finish(*row.action);
        return;
      }
      later_modal(row.id, row.label, row.later);
    };
    items.push_back(ListItem::fixed(std::string(row.id), std::string(row.label),
                                    kind_name(ItemKind::kExec),
                                    std::move(press)));
  }
  shell_.push_menu(std::make_unique<SubMenu>("exec", "Exec", std::move(items)));
}

void MainMenu::self() { shell_.open(std::make_unique<SelfPage>(shell_)); }

void MainMenu::docs() {
  // A second press while it serves stops it.
  const std::string said = docs_->running() ? docs_->close() : docs_->open();
  shell_.show(std::make_unique<MessageModal>(shell_, "docs", "Docs",
                                             std::vector<std::string>{said}));
}

std::string MainMenu::docs_label() const {
  return docs_ != nullptr && docs_->running() ? "Docs (running)" : "Docs";
}

void MainMenu::snake() {
  // The user, 2026-12-10: "uma aba com o jogo da snakeio enquanto compila".
  shell_.open(std::make_unique<SnakePage>(shell_));
}

void MainMenu::options() {
  // The user, 2026-12-12: "Faz um sistema de temas em no menu de
  // configuracoes que esta vazio".
  shell_.open(std::make_unique<OptionsPage>(
      config_file(std::getenv("XDG_CONFIG_HOME"), std::getenv("HOME"))));
}

void MainMenu::projects() {
  // The user, 2026-12-22: "cria um menu de projetos ativos". With no project
  // yet, the home's projects folder (the phone's ~/projects).
  const char* home = std::getenv("HOME");
  shell_.open(std::make_unique<ProjectsPage>(
      config_file(std::getenv("XDG_CONFIG_HOME"), home),
      std::filesystem::path(home == nullptr ? "" : home) / "projects",
      maestro_source(),
      ProjectHooks{
          .libraries = model_.libraries(),
          .picked =
              [this](const std::filesystem::path& project) {
                // Build Config and Build are this project's from now on: the
                // one before's options (-x) would refuse a build here.
                const auto settings = load_settings(project / kSettingsFile);
                const auto options =
                    settings ? parse_args(settings->args)
                             : std::expected<Options, std::string>(Options{});
                model_.apply(options.value_or(Options{}));
              },
          .self = [this] { self(); },
          .say =
              [this](const std::string& text) {
                shell_.show(std::make_unique<MessageModal>(
                    shell_, "projects-problem", "Projects",
                    std::vector<std::string>{text}));
              },
      }));
}

void MainMenu::help() { shell_.open(std::make_unique<HelpPage>(shell_)); }

void MainMenu::about() {
  shell_.show(std::make_unique<TextModal>(
      shell_, "about", "About",
      std::vector<std::string>{
          "maestro: OwlView's build, in C++23.",
          "It builds, signs and installs the APK of the project it remembers, "
          "natively on Termux, and talks to the phone's adbd over TLS by "
          "itself.",
          "The interface: windows and tabs as Emacs keeps them, over virtual "
          "classes (src/ui/page.h), the same on the phone upright, lying, and "
          "on a PC.",
          "Agents see and drive it through AgentView and AgentControl.",
          "github.com/JoaoRoch4/maestro-build",
      }));
}

void MainMenu::later_tab(std::string_view id, std::string_view title,
                         std::string_view later) {
  shell_.open(std::make_unique<TextPage>(
      std::string(id), std::string(title),
      std::vector<std::string>{std::string(later), "",
                               "Coming later (AutorTodo.md)."}));
}

void MainMenu::later_modal(std::string_view id, std::string_view title,
                           std::string_view later) {
  shell_.show(std::make_unique<MessageModal>(
      shell_, std::string(id), std::string(title),
      std::vector<std::string>{std::string(later),
                               "Coming later (AutorTodo.md)."}));
}

void MainMenu::later_submenu(std::string_view id, std::string_view title,
                             std::span<const MenuChoice> choices,
                             std::string_view later) {
  std::vector<ListItem> items;
  for (const MenuChoice& choice : choices) {
    std::function<void()> press = [this, choice, later] {
      later_modal(choice.id, choice.label, later);
    };
    items.push_back(
        ListItem::fixed(std::string(choice.id), std::string(choice.label),
                        kind_name(ItemKind::kExec), std::move(press)));
  }
  shell_.push_menu(std::make_unique<SubMenu>(
      std::string(id), std::string(title), std::move(items)));
}

SelfPage::SelfPage(Shell& shell) : ListPage("self", "Self"), shell_(shell) {}

std::vector<ListItem> SelfPage::items() {
  std::vector<ListItem> items;
  for (const SelfRow& row : kSelfRows) {
    items.push_back(ListItem::fixed(
        std::string(row.id), std::string(row.label), kind_name(ItemKind::kExec),
        [this, &row] { shell_.finish(row.action); }));
  }
  return items;
}

HelpPage::HelpPage(Shell& shell) : ListPage("help", "Help"), shell_(shell) {}

std::vector<ListItem> HelpPage::items() {
  return {
      ListItem::fixed("help-keys", "Keys", kind_name(ItemKind::kTab),
                      [this] {
                        shell_.open(std::make_unique<TextPage>(
                            "help-keys", "Keys", key_lines()));
                      }),
      ListItem::fixed("help-usage", "Usage (maestro usage)",
                      kind_name(ItemKind::kExec),
                      [this] { shell_.finish(MenuAction::kUsage); }),
      ListItem::fixed(
          "help-agents", "Agents", kind_name(ItemKind::kTab),
          [this] {
            shell_.open(std::make_unique<TextPage>(
                "help-agents", "Agents",
                std::vector<std::string>{
                    "AgentView: the screen as plain text and the state "
                    "(windows, tabs, focus, modal, buttons by id).",
                    "AgentControl: presses a button by its id, sends a key by "
                    "its name (Up, Tab, Esc, C-x...) or a window command.",
                    "Both reach a running interface through its loop "
                    "(Shell::post()); a bridge for agents outside maestro "
                    "(MCP, HTTP) is to come.",
                }));
          }),
      ListItem::fixed("help-api", "API", kind_name(ItemKind::kTab),
                      [this] {
                        shell_.open(std::make_unique<TextPage>(
                            "help-api", "API",
                            std::vector<std::string>{
                                "maestro's API, for agents and scripts.", "",
                                "Coming later (AutorTodo.md)."}));
                      }),
  };
}

}  // namespace maestro
