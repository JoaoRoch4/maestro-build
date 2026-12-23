// SPDX-License-Identifier: BSD-3-Clause

// What a project's CMakePresets.json says about a configure preset:
// targets.py's configure_preset() and vcpkg_root(), in C++.

#ifndef MAESTRO_PRESETS_H
#define MAESTRO_PRESETS_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * A project's configure presets, read once: each one's cache variables
 * with what it inherits merged (its own last), and $env{NAME} and
 * ${sourceDir} expanded as CMake does.
 */
class Presets : public MaestroBase {
 public:
  /** How $env{NAME} reads the environment: std::getenv, or the tests'. */
  using Env = std::function<std::optional<std::string>(const std::string&)>;

  /** The presets of the project at root (its CMakePresets.json). */
  [[nodiscard]] static std::expected<Presets, std::string> read(
      const std::filesystem::path& root);
  /** The presets in json, for the project at root. */
  [[nodiscard]] static std::expected<Presets, std::string> parse(
      std::string_view json, std::filesystem::path root);

  /** Every configure preset's name, sorted. */
  [[nodiscard]] std::vector<std::string> names() const;

  /** A configure preset with what it inherits, expanded. */
  struct Resolved {
    /** Its cache variables, each a string (a bool is "ON" or "OFF"). */
    std::map<std::string, std::string> cache;
    /** The environment it sets for CMake (and vcpkg). */
    std::map<std::string, std::string> environment;
    /** Its build dir (binaryDir), when it or a parent has one. */
    std::optional<std::filesystem::path> binary_dir;
  };

  /**
   * preset with what it inherits merged (its own last), expanded with env.
   * An error names a preset that isn't there.
   */
  [[nodiscard]] std::expected<Resolved, std::string> resolve(
      const std::string& preset, const Env& env) const;

  /**
   * preset's cache variables, inherited ones too, expanded with env; each
   * a string (a bool is "ON" or "OFF"). An error names a preset that isn't
   * there.
   */
  [[nodiscard]] std::expected<std::map<std::string, std::string>, std::string>
  cache_variables(const std::string& preset, const Env& env) const;

  /**
   * The vcpkg of preset's toolchain (CMAKE_TOOLCHAIN_FILE is
   * <vcpkg>/scripts/buildsystems/vcpkg.cmake); nullopt without one.
   */
  [[nodiscard]] std::expected<std::optional<std::filesystem::path>, std::string>
  vcpkg_root(const std::string& preset, const Env& env) const;

  /** std::getenv, as an Env. */
  [[nodiscard]] static std::optional<std::string> process_env(
      const std::string& name);

 private:
  /** A preset as the file has it: its parents and its own variables. */
  struct Preset {
    std::vector<std::string> inherits;
    std::map<std::string, std::string> variables;
    std::map<std::string, std::string> environment;
    std::optional<std::string> binary_dir;
  };

  Presets(std::map<std::string, Preset> presets, std::filesystem::path root);
  /** The merge, not expanded yet. */
  [[nodiscard]] std::expected<Preset, std::string> merged(
      const std::string& name, int depth) const;

  std::map<std::string, Preset> presets_;
  std::filesystem::path root_;
};

}  // namespace maestro

#endif  // MAESTRO_PRESETS_H
