// SPDX-License-Identifier: BSD-3-Clause

// Why a build compiles what it compiles, and how much of it ccache had.

#ifndef MAESTRO_BUILDREASONS_H
#define MAESTRO_BUILDREASONS_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"

namespace maestro {

/** ccache's counters (`ccache --print-stats`), of its whole life. */
struct CcacheStats {
  std::int64_t hits = 0;        /**< Direct and preprocessed together. */
  std::int64_t misses = 0;      /**< Compiled, then kept. */
  std::int64_t uncacheable = 0; /**< The PCH it could not use. */
  std::int64_t cleanups = 0;    /**< Times it dropped entries for room. */
  std::int64_t kibibytes = 0;   /**< What it holds. */
  std::int64_t max_kibibytes = 0;

  bool operator==(const CcacheStats&) const = default;
};

/** answer's counters; nullopt when it isn't ccache's. */
[[nodiscard]] std::optional<CcacheStats> ccache_stats(std::string_view answer);

/** What a build did to them, in a line: `ccache: 84 of 136 …`. */
[[nodiscard]] std::string ccache_line(const CcacheStats& before,
                                      const CcacheStats& after);

/** A reason ninja gives for running steps, and how many it runs for it. */
struct Reason {
  std::string what;
  int steps = 0;

  bool operator==(const Reason&) const = default;
};

/**
 * The reasons in `ninja -n -d explain`'s answer, the one behind most steps
 * first: a file newer than what was made of it, a command line that changed,
 * an output that isn't there. The steps that only follow those ("is dirty")
 * are left out.
 */
[[nodiscard]] std::vector<Reason> build_reasons(std::string_view answer);

/**
 * The two around a target's build, on its log (the user, 2026-12-23: "toda
 * vez que eu vou compilar, ele compila do zero"): before() asks ninja what
 * it will run and why, building nothing; after() says how many compiles
 * ccache answered. Both only inform: a ninja or a ccache that doesn't answer
 * says nothing.
 */
class BuildReasons : public MaestroBase {
 public:
  /** How many reasons before() names. */
  static constexpr std::size_t kShown = 5;

  /** For the build in build_dir; through_native: as CMakeStep's. */
  BuildReasons(Runner& runner, std::filesystem::path build_dir,
               bool through_native);

  void before(std::ostream& out);
  void after(std::ostream& out);

 private:
  std::optional<std::string> ask(std::vector<std::string> argv);

  Runner& runner_;
  std::filesystem::path build_dir_;
  bool through_native_;
  std::optional<CcacheStats> stats_;
};

}  // namespace maestro

#endif  // MAESTRO_BUILDREASONS_H
