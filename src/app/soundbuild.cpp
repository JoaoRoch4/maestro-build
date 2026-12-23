// SPDX-License-Identifier: BSD-3-Clause

#include "soundbuild.h"

#include <PCH.h>

#include "options.h"
#include "sourcetree.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

constexpr auto kSoundExtensions =
    std::to_array<std::string_view>({".mp3", ".wav", ".flac", ".m4a", ".ogg"});

constexpr std::string_view kSoundsFolder = "sounds";

// The start's silence cut, sample by sample (its default, an average of 20
// ms, would eat a click); turned around, the end's too. Opus is always 48
// kHz, and the app's reader takes one or two channels.
constexpr std::string_view kSoundFilter =
    "silenceremove=start_periods=1:start_threshold=-50dB:detection=peak:"
    "window=0,areverse,"
    "silenceremove=start_periods=1:start_threshold=-50dB:detection=peak:"
    "window=0,areverse,"
    "aformat=sample_rates=48000:channel_layouts=mono|stereo";

bool is_sound(const fs::path& file) {
  return std::ranges::contains(kSoundExtensions, file.extension().string());
}

std::vector<std::string> ffmpeg_opus(const fs::path& source,
                                     const fs::path& output) {
  // bitexact: the same sound gives the same bytes, so git sees no change.
  return {"ffmpeg",
          "-v",
          "error",
          "-nostdin",
          "-y",
          "-i",
          source.string(),
          "-vn",
          "-map_metadata",
          "-1",
          "-af",
          std::string(kSoundFilter),
          "-c:a",
          "libopus",
          "-b:a",
          "96k",
          "-fflags",
          "+bitexact",
          "-flags:a",
          "+bitexact",
          "-f",
          "opus",
          output.string()};
}

// Whether the .opus was made after the sound last changed.
bool sound_current(const fs::path& source, const fs::path& output) {
  std::error_code error;
  const fs::file_time_type made = fs::last_write_time(output, error);
  if (error) return false;
  const fs::file_time_type changed = fs::last_write_time(source, error);
  return !error && changed <= made;
}

}  // namespace

SoundBuild::SoundBuild(Runner& runner, PhoneAccess access, std::ostream& out)
    : runner_(runner), access_(access), out_(out) {}

std::vector<fs::path> SoundBuild::sources(const fs::path& folder) {
  std::vector<fs::path> found = own_files(folder);
  const bool all = std::ranges::contains(folder, fs::path(kSoundsFolder));
  std::erase_if(found, [&](const fs::path& file) {
    return !is_sound(file) ||
           (!all && !std::ranges::contains(
                        file.parent_path().lexically_relative(folder),
                        fs::path(kSoundsFolder)));
  });
  return found;
}

int SoundBuild::run(const std::vector<fs::path>& paths, bool again) {
  std::map<SoundOutcome, int> count;
  made_.clear();
  for (const fs::path& path : paths) {
    std::error_code error;
    if (fs::is_directory(path, error)) {
      for (const fs::path& source : sources(path)) ++count[one(source, again)];
    } else if (!fs::is_regular_file(path, error)) {
      ++count[failed(path, "no such file or folder")];
    } else if (!is_sound(path)) {
      ++count[failed(path, "no sound (.mp3, .wav, .flac, .m4a or .ogg)")];
    } else {
      ++count[one(path, again)];
    }
  }
  if (count.empty()) {
    out_ << "sounds: no .mp3, .wav, .flac, .m4a or .ogg in a sounds folder "
            "there\n"
         << std::flush;
    return 0;
  }
  out_ << std::format("sounds: {} compiled, {} current, {} failed\n",
                      count[SoundOutcome::kCompiled],
                      count[SoundOutcome::kCurrent],
                      count[SoundOutcome::kFailed])
       << std::flush;
  return count[SoundOutcome::kFailed] == 0 ? 0 : 1;
}

SoundOutcome SoundBuild::one(const fs::path& source, bool again) {
  const fs::path output = fs::path(source).replace_extension(".opus");
  const auto [of, first] = made_.try_emplace(output, source);
  if (!first && of->second != source) {
    return failed(source,
                  std::format("{} is already {}'s", output.filename().string(),
                              of->second.filename().string()));
  }
  if (!first || (!again && sound_current(source, output))) {
    return SoundOutcome::kCurrent;
  }
  if (!has_ffmpeg()) {
    return failed(source,
                  "no ffmpeg (Termux: pkg install ffmpeg; Fedora: dnf install "
                  "ffmpeg-free)");
  }
  // Beside it and then in its place: a failure leaves the old one whole.
  fs::path fresh = output;
  fresh += ".new";
  const std::vector<std::string> argv = ffmpeg_opus(source, fresh);
  const std::expected<Captured, std::string> ran = capture(argv);
  std::error_code error;
  if (!ran || !ran->ok()) {
    fs::remove(fresh, error);
    return failed(source, std::format("{}\n{}", shell_join(argv),
                                      ran ? ran->out : ran.error()));
  }
  fs::rename(fresh, output, error);
  if (error) {
    return failed(source, std::format("can't write {}: {}", output.string(),
                                      error.message()));
  }
  out_ << std::format("{} -> {}\n", shown_path(source), shown_path(output))
       << std::flush;
  return SoundOutcome::kCompiled;
}

SoundOutcome SoundBuild::failed(const fs::path& source, std::string_view why) {
  while (why.ends_with('\n')) why.remove_suffix(1);
  out_ << std::format("{}: failed: {}\n", shown_path(source), why)
       << std::flush;
  return SoundOutcome::kFailed;
}

bool SoundBuild::has_ffmpeg() {
  if (!ffmpeg_) {
    const auto answer = capture({"ffmpeg", "-version"});
    ffmpeg_ = answer && answer->ok();
  }
  return *ffmpeg_;
}

std::expected<Captured, std::string> SoundBuild::capture(
    std::vector<std::string> argv) {
  if (access_.natively()) argv = termux(access_, std::move(argv));
  return runner_.capture(argv);
}

}  // namespace maestro
