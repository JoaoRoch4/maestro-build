// SPDX-License-Identifier: BSD-3-Clause

// The background apps closed before a build, --free-memory (-M). It was
// FreeMemory.py, a tool of its own in Termux's ~/.local/bin, until it went
// missing there (the user, 2026-12-22: "já faz aquela lógica de liberar
// memória em C++ mesmo dentro do maestro").

#ifndef MAESTRO_FREEMEMORY_H
#define MAESTRO_FREEMEMORY_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"

namespace maestro {

/**
 * Closes what runs in the background through the phone's shell. Unlike the
 * boost it suspends nothing, so there is nothing to undo: `am force-stop` on
 * the user's own apps (and Chrome, YouTube, YouTube Music), `am kill` on
 * every other app, the system's included, which only takes down what is in
 * the background and safe to kill, then `am kill-all` for the cached
 * processes.
 */
class FreeMemory : public MaestroBase {
 public:
  /** What goes, each list sorted. */
  struct Plan {
    std::vector<std::string> stopped; /**< `am force-stop`. */
    std::vector<std::string> killed;  /**< `am kill`. */

    bool operator==(const Plan&) const = default;
  };

  /**
   * shell on the phone; own: prefixes kept besides Boost::keep_prefixes()
   * (the project's app); free_mb: the free memory, to show what it gained.
   */
  FreeMemory(PhoneShell shell, std::vector<std::string> own,
             std::function<int()> free_mb, std::function<void(int)> sleep);

  /**
   * What goes of the packages running: never one of kept, of own or of
   * Boost::keep_prefixes(), nor the system's core. Mail is the exception
   * among those: killed in the background but never stopped, as a stopped
   * app gets no push until it is opened again.
   */
  static Plan plan(const std::set<std::string>& running,
                   const std::set<std::string>& third_party,
                   const std::set<std::string>& kept,
                   const std::vector<std::string>& own);
  /**
   * The packages with a process under an app's uid (u0_a…; not isolated,
   * nor the system's) in the output of `ps -A -o USER,NAME`. A process names
   * itself, and these names go into shell commands: one that isn't a
   * package's name is left out.
   */
  static std::set<std::string> app_processes(std::string_view ps);

  /**
   * The step `free memory`. With browsers_on every Firefox, Chrome, YouTube
   * and YouTube Music stay (-w).
   */
  void run(bool browsers_on, std::ostream& out);

 private:
  PhoneShell shell_;
  std::vector<std::string> own_;
  std::function<int()> free_mb_;
  std::function<void(int)> sleep_;
};

}  // namespace maestro

#endif  // MAESTRO_FREEMEMORY_H
