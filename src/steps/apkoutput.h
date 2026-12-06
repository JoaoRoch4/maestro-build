// SPDX-License-Identifier: BSD-3-Clause

// The APK step's output (androiddeployqt, then Gradle) in a file of its
// own, and the part of it shown on the screen: apkoutput.py, in C++.

#ifndef MAESTRO_APKOUTPUT_H
#define MAESTRO_APKOUTPUT_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"

namespace maestro {

/**
 * While a build streams: the APK step's lines go whole into
 * logs/gradle-<preset>-<stamp>.log (Gradle at info level, the user's
 * request of 2026-11-20), and the screen gets what Gradle shows at its
 * default level, every warning and error; with verbose, all of it.
 */
class ApkOutput : public MaestroBase {
 public:
  /** How many of each kind of file stay in logs/, the newest. */
  static constexpr int kKept = 20;

  /**
   * For preset's build that began then, its files in logs (the project's
   * logs/).
   */
  ApkOutput(std::filesystem::path logs, std::string_view preset,
            std::chrono::system_clock::time_point began, bool verbose);
  ApkOutput(const ApkOutput&) = delete;
  ApkOutput& operator=(const ApkOutput&) = delete;
  ~ApkOutput();

  /**
   * The stream's filter: line kept in the file while in the APK step;
   * whether the screen gets it.
   */
  bool show(std::string_view line);
  /** The file closed and the old ones gone; whether there was an APK step. */
  bool close();
  /** The file's last lines on out: a failed APK step's whole story. */
  void tail(std::ostream& out, int lines = 60) const;

  /** logs/gradle-<preset>-<stamp>.log. */
  [[nodiscard]] const std::filesystem::path& path() const
      MAESTRO_LIFETIMEBOUND {
    return path_;
  }
  /** logs/java-<preset>-<stamp>.log: the Gradle daemon's part. */
  [[nodiscard]] const std::filesystem::path& java_path() const
      MAESTRO_LIFETIMEBOUND {
    return java_path_;
  }

 private:
  std::filesystem::path logs_;
  std::filesystem::path path_;
  std::filesystem::path java_path_;
  bool verbose_;
  bool inside_ = false;
  std::optional<std::ofstream> file_;
};

}  // namespace maestro

#endif  // MAESTRO_APKOUTPUT_H
