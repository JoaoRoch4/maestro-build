// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_LIBRARYCONTROL_H
#define MAESTRO_LIBRARYCONTROL_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/** Where a library project's .a files (its libs/) stand. */
enum class LibraryState : std::uint8_t {
  kBuilt,    /**< Made from the sources as they are now. */
  kOutdated, /**< Never made by maestro, or a source changed since. */
  kBuilding, /**< `maestro libs` compiles it now, or it waits its turn. */
  /** Tried with these sources, not finished: failed, stopped or killed. */
  kFailed,
};

/**
 * What the Projects tab does to the user's libraries, owl-stl and vkl (the
 * user, 2026-12-22: "Faz maestro compilar o owlstl e vkl na aba projetos e
 * automaticamente se tiver defasado"): the app gives the real one
 * (LibraryRuns), the tests their own.
 */
class LibraryControl : public MaestroBase {
 public:
  LibraryControl() = default;
  LibraryControl(const LibraryControl&) = delete;
  LibraryControl& operator=(const LibraryControl&) = delete;
  virtual ~LibraryControl() = default;

  /** Cheap enough for every frame. */
  [[nodiscard]] virtual LibraryState state(
      const std::filesystem::path& project) = 0;
  /**
   * These compiled in the background, one after another; why not, when it
   * couldn't start.
   */
  [[nodiscard]] virtual std::optional<std::string> start(
      const std::vector<std::filesystem::path>& projects) = 0;
  /** The compile project is part of, ended. */
  virtual void stop(const std::filesystem::path& project) = 0;
};

}  // namespace maestro

#endif  // MAESTRO_LIBRARYCONTROL_H
