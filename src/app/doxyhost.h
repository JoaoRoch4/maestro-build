// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_DOXYHOST_H
#define MAESTRO_DOXYHOST_H

#include <PCH.h>

#include "docscontrol.h"
#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/**
 * maestro as the host of the project's Doxygen HTML (the user, 2026-12-09:
 * "ligue o server do doxygen do owlview e abra no ff", "faz o maestro doxy
 * open firefox", "e o maestro vira o host", "ai tambem maestro doxy close",
 * "depois faz o maestro chamar o doxygen automaticamente no build doc").
 *
 * It makes nothing: -d's Doxygen (LintStep) writes `<build>/doc/html`. open
 * serves the newest of them with cpp-httplib's server, in a process of its
 * own (`maestro doxy host <html>`, a session of its own: it outlives the
 * maestro that started it), on 127.0.0.1:8750, then opens Firefox on it;
 * close stops it. The host's pid goes to a file in the project's logs/;
 * before a signal, its `/proc/<pid>/cmdline` must still be a host's.
 */
class DoxyHost : public MaestroBase {
 public:
  /** Where the host listens, on the phone's own address. */
  static constexpr int kPort = 8750;
  /** The browser open opens (the user's, the proot's xdg-open's). */
  static constexpr std::string_view kBrowser = "org.mozilla.firefox";

  /**
   * What reaches outside the Runner, so the tests give their own: whether
   * the HTML answers at a port, a process's cmdline, and a signal to stop
   * one. Plain function pointers (CLAUDE.md's rule 11).
   */
  struct Hooks {
    bool (*answers)(int port);
    std::string (*cmdline_of)(pid_t pid);
    bool (*stop)(pid_t pid);

    /** The real ones: HTTP, /proc, kill(). */
    static Hooks system();
  };

  /**
   * The host of project's HTML; maestro: this program (the host is it);
   * access: how Termux's am is reached; out: what it says.
   */
  DoxyHost(Runner& runner, PhoneAccess access, std::filesystem::path project,
           std::filesystem::path maestro, std::ostream& out,
           Hooks hooks = Hooks::system());

  /** The newest `build/<folder>/doc/html` with an index.html; none yet. */
  [[nodiscard]] static std::optional<std::filesystem::path> newest_html(
      const std::filesystem::path& project);
  /** The page open opens. */
  [[nodiscard]] static std::string url();
  /** Whether a cmdline (NUL-separated) is a host's: `… doxy host …`. */
  [[nodiscard]] static bool is_host(std::string_view cmdline);
  /** The host's pid file in project. */
  [[nodiscard]] static std::filesystem::path pid_file(
      const std::filesystem::path& project);

  /** The host's pid, while one serves this project's HTML. */
  [[nodiscard]] std::optional<pid_t> running() const;
  /** The host up (unless it already is), then Firefox on it. */
  [[nodiscard]] bool open();
  /** The host stopped; true also when none was running. */
  [[nodiscard]] bool close();

  /**
   * The host itself (`maestro doxy host <html>`): html served on
   * 127.0.0.1:port until SIGTERM or SIGINT; its exit code (1 when the
   * port can't be had).
   */
  static int serve(const std::filesystem::path& html, int port);

 private:
  // The host started on html: its pid, once it answers.
  [[nodiscard]] std::expected<pid_t, std::string> start(
      const std::filesystem::path& html);
  // Firefox on url() (on the PC, the address alone).
  [[nodiscard]] bool browse();

  Runner& runner_;
  PhoneAccess access_;
  std::filesystem::path project_;
  std::filesystem::path maestro_;
  std::ostream& out_;
  Hooks hooks_;
};

/**
 * The main menu's Docs on a DoxyHost: open and close as `maestro doxy`
 * does them, what they say given back for the menu's message.
 */
class DoxyDocs : public DocsControl {
 public:
  DoxyDocs(Runner& runner, PhoneAccess access, std::filesystem::path project,
           std::filesystem::path maestro);

  [[nodiscard]] bool running() const override {
    return host_.running().has_value();
  }
  std::string open() override;
  std::string close() override;

 private:
  // What the host said since the last press.
  std::string said();

  std::ostringstream out_;
  // Writes to out_: declared after it.
  DoxyHost host_;
};

}  // namespace maestro

#endif  // MAESTRO_DOXYHOST_H
