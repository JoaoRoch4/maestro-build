// SPDX-License-Identifier: BSD-3-Clause

// The menu's choices between runs (reflect-cpp, the user's request), in
// .maestro.yaml at the app's root (ignored by git), which both
// sides read.

#ifndef MAESTRO_SETTINGS_H
#define MAESTRO_SETTINGS_H

#include <PCH.h>

namespace maestro {

inline constexpr std::string_view kSettingsFile = ".maestro.yaml";

struct Settings {
  /**
   * The last build in this project as the words of its command line ("max",
   * "jobs", "2"), from the menu or typed: read back through parse_args(), as
   * a command line is. The menu starts from it, and `maestro again` runs it
   * again.
   */
  std::vector<std::string> args;
  /** The wireless debugging port that worked last; empty for none. */
  std::string adb_port;

  bool operator==(const Settings&) const = default;
};

/**
 * The settings in file: the defaults when there is none, an error when it
 * can't be read (a field missing takes its default).
 */
[[nodiscard]] std::expected<Settings, std::string> load_settings(
    const std::filesystem::path& file);

/**
 * Writes them whole (a new file renamed over the old one); the error, if
 * any.
 */
[[nodiscard]] std::optional<std::string> save_settings(
    const std::filesystem::path& file, const Settings& settings);

/**
 * What maestro keeps outside any project (config_file(): the user's config
 * folder), so it runs from anywhere.
 */
struct LastBuild {
  std::string project;           /**< Where it ran. */
  std::vector<std::string> args; /**< Its words, as Settings::args. */

  bool operator==(const LastBuild&) const = default;
};

/**
 * What adb remembers between runs (phone.h, Adb; the user, 2026-12-05:
 * "faz o maestro lembrar disso"): the phone's, not a project's.
 */
struct AdbMemory {
  /** The wireless debugging port that connected last; empty for none. */
  std::string port;
  /** When, in seconds since the epoch; 0 for never. */
  std::int64_t connected = 0;

  bool operator==(const AdbMemory&) const = default;
};

struct Config {
  /** The project it builds: the last one, changed by change proj -C. */
  std::string project;
  /** The last build, in whichever project: what `maestro again -L` runs. */
  LastBuild last;
  /** adb's port and when it connected. */
  AdbMemory adb;
  /**
   * The theme maestro draws in, by its id in owl's kThemes ("ubuntu");
   * empty or unknown: the default (the user, 2026-12-12: "faz essa lista e
   * possa ser possivel mudar de tema em runtime").
   */
  std::string theme;

  bool operator==(const Config&) const = default;
};

/** The config in file, as load_settings() reads settings. */
[[nodiscard]] std::expected<Config, std::string> load_config(
    const std::filesystem::path& file);

/** Writes it whole, creating its folder; the error, if any. */
[[nodiscard]] std::optional<std::string> save_config(
    const std::filesystem::path& file, const Config& config);

}  // namespace maestro

#endif  // MAESTRO_SETTINGS_H
