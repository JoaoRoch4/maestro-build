// SPDX-License-Identifier: BSD-3-Clause

// The interface's frame rate (the user, 2026-12-10: "Seria legal se tivesse
// tipo um efeito de animação, aí você cria uma biblioteca usando o std
// chrono. Aí se simula como se o app estivesse rodando a 60 fps"; "o app vai
// ter um tique e um relógio interno, como se fosse um frame rate mesmo, a 60
// fps"). The Shell owns one FrameClock: while anything animates, it draws a
// frame every 1/60 s; when nothing does, it sleeps and costs no battery.
// A page animates by overriding Page::animate(), which the Shell calls once
// a frame, on the UI thread; a Tween is a value moving between two others in
// time (the menu window sliding open and shut).

#ifndef MAESTRO_FRAMECLOCK_H
#define MAESTRO_FRAMECLOCK_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"

namespace maestro {

/** The clock frames and tweens count in. */
using FrameTime = std::chrono::steady_clock;

/** A curve from 0 to 1 over the time 0 to 1. */
using Easing = double (*)(double);

/** As fast at the end as at the start. */
constexpr double ease_linear(double t) { return t; }
/** Fast first, slowing down to rest: what opens and shuts. */
constexpr double ease_out_cubic(double t) {
  const double left = 1.0 - t;
  return 1.0 - (left * left * left);
}

/**
 * A value on its way from one number to another, length long, along an
 * easing curve. Started again before it arrives, it leaves from where it is,
 * so a reversal mid-way doesn't jump.
 */
class Tween : public MaestroBase {
 public:
  /** At rest at value. */
  explicit Tween(double value = 0.0, Easing easing = ease_out_cubic)
      : from_(value), to_(value), easing_(easing) {}

  /** Toward to, from the value at now, in length. */
  void start(double to, FrameTime::duration length, FrameTime::time_point now);
  /** The value at now. */
  [[nodiscard]] double value(FrameTime::time_point now) const;
  /** Where it goes (or rests). */
  [[nodiscard]] double target() const { return to_; }
  /** Whether it still moves at now. */
  [[nodiscard]] bool running(FrameTime::time_point now) const;

 private:
  double from_;
  double to_;
  Easing easing_;
  FrameTime::time_point begin_{};
  FrameTime::duration length_{};
};

/**
 * The tick: while frames are wanted (want()), a std::jthread calls tick 60
 * times a second, at fixed steps of the steady clock (a late frame is
 * dropped, not caught up); unwanted, the thread waits and wakes no one.
 * tick runs on the clock's thread: the Shell's posts a frame to the UI
 * thread (Shell::wake) and says whether a loop took it.
 */
class FrameClock : public MaestroBase {
 public:
  /** One frame: 1/60 s. */
  static constexpr FrameTime::duration kFrame =
      std::chrono::duration_cast<FrameTime::duration>(
          std::chrono::nanoseconds(1'000'000'000 / 60));

  explicit FrameClock(std::function<bool()> tick);
  /** Stops the thread and waits for it. */
  ~FrameClock();
  FrameClock(const FrameClock&) = delete;
  FrameClock& operator=(const FrameClock&) = delete;

  /** Whether frames are wanted: the ticks start, or stop. */
  void want(bool frames) MAESTRO_EXCLUDES(mutex_);
  /** Whether frames are wanted now. */
  [[nodiscard]] bool wanted() const MAESTRO_EXCLUDES(mutex_);
  /** The frames a loop took so far. */
  [[nodiscard]] std::uint64_t frames() const {
    return frames_.load(std::memory_order_relaxed);
  }

 private:
  void run(const std::stop_token& stop) MAESTRO_EXCLUDES(mutex_);

  std::function<bool()> tick_;
  mutable Mutex mutex_;
  std::condition_variable_any wake_;
  bool wanted_ MAESTRO_GUARDED_BY(mutex_) = false;
  std::atomic<std::uint64_t> frames_{0};
  // Last: it stops before what it uses goes.
  std::jthread thread_;
};

}  // namespace maestro

#endif  // MAESTRO_FRAMECLOCK_H
