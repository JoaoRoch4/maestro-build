// SPDX-License-Identifier: BSD-3-Clause

#include "frameclock.h"

#include <PCH.h>

namespace maestro {

void Tween::start(double to, FrameTime::duration length,
                  FrameTime::time_point now) {
  from_ = value(now);
  to_ = to;
  begin_ = now;
  length_ = length;
}

double Tween::value(FrameTime::time_point now) const {
  if (!running(now)) return now < begin_ ? from_ : to_;
  const std::chrono::duration<double> done = now - begin_;
  const std::chrono::duration<double> whole = length_;
  return from_ + ((to_ - from_) * easing_(done / whole));
}

bool Tween::running(FrameTime::time_point now) const {
  return length_ > FrameTime::duration::zero() && now >= begin_ &&
         now < begin_ + length_ && from_ != to_;
}

FrameClock::FrameClock(std::function<bool()> tick) : tick_(std::move(tick)) {
  thread_ = std::jthread([this](const std::stop_token& stop) { run(stop); });
}

FrameClock::~FrameClock() {
  // The wait takes the stop token: request_stop() wakes it.
  thread_.request_stop();
  if (thread_.joinable()) thread_.join();
}

void FrameClock::want(bool frames) {
  MutexLock lock(mutex_);
  if (wanted_ == frames) return;
  wanted_ = frames;
  wake_.notify_all();
}

bool FrameClock::wanted() const {
  MutexLock lock(mutex_);
  return wanted_;
}

void FrameClock::run(const std::stop_token& stop) {
  MutexLock lock(mutex_);
  while (!stop.stop_requested()) {
    // Asleep until frames are wanted.
    wake_.wait(lock, stop, [this]() MAESTRO_REQUIRES(mutex_) {
      return wanted_;
    });
    FrameTime::time_point next = FrameTime::now();
    while (wanted_ && !stop.stop_requested()) {
      // The tick without the lock: it takes the Shell's.
      lock.unlock();
      if (tick_()) frames_.fetch_add(1, std::memory_order_relaxed);
      lock.lock();
      next += kFrame;
      // Late (a slow frame, a suspended process): the frames missed are
      // dropped, the next one a frame from now.
      if (const FrameTime::time_point now = FrameTime::now(); next <= now) {
        next = now + kFrame;
      }
      wake_.wait_until(lock, stop, next, [this]() MAESTRO_REQUIRES(mutex_) {
        return !wanted_;
      });
    }
  }
}

}  // namespace maestro
