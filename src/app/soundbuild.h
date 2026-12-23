// SPDX-License-Identifier: BSD-3-Clause
// A project's sounds made into Opus files (the user, 2026-12-23: "Faz o
// marstro compilar os sons"): `maestro sounds`, for the app's libsounds.a,
// which holds .opus files and decodes them with libopus.
#ifndef MAESTRO_SOUNDBUILD_H
#define MAESTRO_SOUNDBUILD_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/** What became of one sound. */
enum class SoundOutcome : std::uint8_t {
  kCompiled,
  kCurrent, /**< Its .opus is as new as the sound. */
  kFailed,
};

/**
 * Every sound (.mp3, .wav, .flac, .m4a, .ogg) to `<its name>.opus` beside
 * it, by ffmpeg, each only when it changed: the silence at both ends cut (a
 * click must be heard at the touch), one or two channels at 48 kHz, and no
 * tags. How loud it is stays: the app brings its sounds to one loudness.
 *
 * One that fails keeps its old .opus: unlike a .spv, it is a file of the
 * project's repository, whose sound may not be there.
 */
class SoundBuild : public MaestroBase {
 public:
  SoundBuild(Runner& runner, PhoneAccess access, std::ostream& out);

  /**
   * The sounds under folder that are the app's own: those in a folder named
   * sounds, at any depth (folder itself counts). Elsewhere a .mp3 may be a
   * test's, or music.
   */
  [[nodiscard]] static std::vector<std::filesystem::path> sources(
      const std::filesystem::path& folder);

  /**
   * Compiles what paths name, folders and files (absolute); again: even
   * what is current. 0, or 1 when a sound failed or a path isn't there.
   */
  [[nodiscard]] int run(const std::vector<std::filesystem::path>& paths,
                        bool again);

 private:
  SoundOutcome one(const std::filesystem::path& source, bool again);
  SoundOutcome failed(const std::filesystem::path& source,
                      std::string_view why);
  // Whether ffmpeg answers, asked once a run.
  bool has_ffmpeg();
  // On the side maestro runs, with its PATH.
  std::expected<Captured, std::string> capture(std::vector<std::string> argv);

  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
  std::optional<bool> ffmpeg_;
  /** Each .opus of this run and the sound it is of: two can't share one. */
  std::map<std::filesystem::path, std::filesystem::path> made_;
};

}  // namespace maestro

#endif  // MAESTRO_SOUNDBUILD_H
