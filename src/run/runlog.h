// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_RUNLOG_H
#define MAESTRO_RUNLOG_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * A run's log: `logs/buildApk-<preset>-<date>.log`, the newest kKept kept
 * (py/'s runlog.py and stamped.py, in C++ since 2026-12-05). The front
 * starts the file and the worker, handed its path (--run-log), goes on in
 * it, so one run has one log; every line of it starts with the hour and the
 * run's time so far (the user, 2026-11-20).
 */
class RunLog : public MaestroBase {
 public:
  /** How many run logs stay in logs/. */
  static constexpr std::size_t kKept = 20;

  /** A new run's log in logs, named for its preset and its start. */
  static std::filesystem::path name_for(const std::filesystem::path& logs,
                                        std::string_view preset,
                                        std::time_t when);

  /**
   * When the run whose log this is began: the stamp in its name, read as
   * local time; nullopt for a --log-file of another name. The front and the
   * worker, two processes, count from it.
   */
  static std::optional<std::time_t> start_of(const std::filesystem::path& log);

  /** The run logs in logs past the newest kKept, removed. */
  static void prune(const std::filesystem::path& logs);

  /**
   * The whole log as it is now, copied into folder under its own name (an
   * earlier copy replaced): the copy's path, or why it couldn't.
   */
  [[nodiscard]] static std::expected<std::filesystem::path, std::string>
  copy_to(const std::filesystem::path& log,
          const std::filesystem::path& folder);

  /**
   * when as the stamps write it, `DD/MM/YYYY HH:MM:SS` (the user,
   * 2026-12-09: "a data em padrao internacional tambem d/m/a h/m/s", then
   * "bota 24h entao"), local, plus clock_offset(). The log's name and the
   * run's time stay on the system's clock, which the front and the worker
   * share.
   */
  static std::string clock(std::time_t when);

  /** clock()'s hour alone, HH:MM:SS. */
  static std::string hour(std::time_t when);

  /** clock()'s date alone, DD/MM/YYYY. */
  static std::string day(std::time_t when);

  /**
   * How far the internet's hour is ahead of the system's, in seconds
   * (OnlineClock): 0 until measured. Any thread may set it; the hours
   * written after it are corrected (the user, 2026-12-09: "ajusta o relogio
   * online").
   */
  static void set_clock_offset(std::int64_t seconds);
  static std::int64_t clock_offset();

  /** What starts a line written at now: `05/12/2026 06:12:01   0:42  `. */
  static std::string prefix(std::time_t now, std::time_t start);
};

/**
 * A stream buffer that writes each line to every sink, a non-blank one
 * started with RunLog::prefix(): stamped.py's Stamped over tee.py's Tee.
 * A line goes out whole when it ends, or as far as it got on a flush.
 */
class StampedBuf : public std::streambuf, public MaestroBase {
 public:
  /** The time now: std::time, or a stand-in of the tests. */
  using Now = std::function<std::time_t()>;

  /** The run began at start; sinks outlive this buffer. */
  StampedBuf(
      std::vector<std::ostream*> sinks, std::time_t start,
      Now now = [] { return std::time(nullptr); });
  StampedBuf(const StampedBuf&) = delete;
  StampedBuf& operator=(const StampedBuf&) = delete;
  ~StampedBuf() override;

 protected:
  int_type overflow(int_type c) override;
  std::streamsize xsputn(const char* text, std::streamsize count) override;
  int sync() override;

 private:
  // pending_ out to the sinks, stamped when it starts a line with text.
  void emit();

  std::vector<std::ostream*> sinks_;
  std::time_t start_;
  Now now_;
  std::string pending_;
  bool at_line_start_ = true;
};

/**
 * A log read as it grows, from an offset (`tail -c +N -F`, without tail):
 * the front shows the worker's lines with it.
 */
class LogTail : public MaestroBase {
 public:
  LogTail(std::filesystem::path log, std::uintmax_t offset);

  /** The whole lines written since the last call, each with its newline. */
  std::vector<std::string> lines();

  /** Everything left, a last line without its newline too. */
  std::vector<std::string> rest();

 private:
  // What the file holds past offset_, appended to pending_.
  void read_more();

  std::filesystem::path log_;
  std::uintmax_t offset_;
  std::string pending_;
};

}  // namespace maestro

#endif  // MAESTRO_RUNLOG_H
