// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_LOGCOPY_H
#define MAESTRO_LOGCOPY_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/**
 * What the build's window does with Copy log (the user, 2026-12-22: "cria um
 * botao copiar arquivo de log", then "E coloca o arquivo na clipboard"): the
 * whole log as a file in downloads, and its text on the phone's clipboard,
 * through Termux:API. A PC gets the file alone.
 */
class LogCopy : public MaestroBase {
 public:
  /**
   * How much text goes to the clipboard, the log's end: Android hands it from
   * one app to another in a transaction of at most 1 MB, two bytes a
   * character, and past that Termux:API fails without a word.
   */
  static constexpr std::uintmax_t kClipboardBytes = 300'000;

  /** downloads: where the file goes (Host::downloads()). */
  LogCopy(Runner& runner, PhoneAccess access, std::filesystem::path downloads);

  /**
   * Copies log, waiting a few seconds at most for the clipboard; what it did,
   * in a line for the window.
   */
  std::string copy(const std::filesystem::path& log);

 private:
  // copy, in downloads, on the clipboard: what to say of it.
  std::string to_clipboard(const std::filesystem::path& copy);

  Runner& runner_;
  PhoneAccess access_;
  std::filesystem::path downloads_;
};

}  // namespace maestro

#endif  // MAESTRO_LOGCOPY_H
