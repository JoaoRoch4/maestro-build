// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_DOCSCONTROL_H
#define MAESTRO_DOCSCONTROL_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * What the main menu's Docs does to the project's Doxygen host (the user,
 * 2026-12-09: "faz o maestro doxy open firefox", "maestro doxy close"):
 * the app gives the real one (DoxyHost's), the tests their own; the menu
 * sees only this.
 */
class DocsControl : public MaestroBase {
 public:
  DocsControl() = default;
  DocsControl(const DocsControl&) = delete;
  DocsControl& operator=(const DocsControl&) = delete;
  virtual ~DocsControl() = default;

  /** Whether the host serves the HTML now (Docs (running)). */
  [[nodiscard]] virtual bool running() const = 0;
  /** The host up and Firefox on it: what it said. */
  virtual std::string open() = 0;
  /** The host stopped: what it said. */
  virtual std::string close() = 0;
};

}  // namespace maestro

#endif  // MAESTRO_DOCSCONTROL_H
