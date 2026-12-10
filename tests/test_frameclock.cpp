// SPDX-License-Identifier: BSD-3-Clause

// The interface's frame rate: a Tween moves between two values along its
// curve; a FrameClock ticks at 60 frames a second while frames are wanted
// and not at all when they aren't.

#include <PCH.h>

#include "frameclock.h"

using maestro::FrameClock;
using maestro::FrameTime;
using maestro::Tween;

TEST_CASE("A tween moves from its value to its target", "[frameclock]") {
  const FrameTime::time_point start{};
  const auto length = std::chrono::milliseconds(100);
  Tween linear(0.0, maestro::ease_linear);
  CHECK_FALSE(linear.running(start));
  linear.start(10.0, length, start);
  CHECK(linear.running(start));
  CHECK(linear.value(start) == 0.0);
  CHECK(linear.value(start + std::chrono::milliseconds(50)) ==
        Catch::Approx(5.0));
  CHECK(linear.value(start + length) == 10.0);
  CHECK_FALSE(linear.running(start + length));
  CHECK(linear.target() == 10.0);
}

TEST_CASE("Easing out is ahead of a straight line", "[frameclock]") {
  STATIC_REQUIRE(maestro::ease_out_cubic(0.0) == 0.0);
  STATIC_REQUIRE(maestro::ease_out_cubic(1.0) == 1.0);
  CHECK(maestro::ease_out_cubic(0.5) > 0.5);
}

TEST_CASE("A tween turned back leaves from where it is", "[frameclock]") {
  const FrameTime::time_point start{};
  const auto length = std::chrono::milliseconds(100);
  Tween tween(1.0);
  tween.start(0.0, length, start);
  const auto mid = start + std::chrono::milliseconds(40);
  const double there = tween.value(mid);
  tween.start(1.0, length, mid);
  CHECK(tween.value(mid) == there);
  CHECK(tween.value(mid + length) == 1.0);
}

TEST_CASE("One frame is a sixtieth of a second", "[frameclock]") {
  STATIC_REQUIRE(FrameClock::kFrame ==
                 std::chrono::nanoseconds(16'666'666));
}

TEST_CASE("The clock ticks only while frames are wanted", "[frameclock]") {
  std::atomic<int> ticks{0};
  FrameClock clock([&ticks] {
    ticks.fetch_add(1);
    return true;
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  CHECK(ticks.load() == 0);

  clock.want(true);
  CHECK(clock.wanted());
  std::this_thread::sleep_for(std::chrono::milliseconds(250));
  clock.want(false);
  // About 15 in a quarter of a second; a busy machine runs late.
  const int ticked = ticks.load();
  CHECK(ticked >= 3);
  CHECK(ticked <= 17);
  CHECK(clock.frames() == static_cast<std::uint64_t>(ticked));

  // Asleep: no more ticks.
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  const int resting = ticks.load();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK(ticks.load() == resting);
}

TEST_CASE("A tick no loop took isn't a frame", "[frameclock]") {
  std::atomic<int> ticks{0};
  FrameClock clock([&ticks] {
    ticks.fetch_add(1);
    return false;
  });
  clock.want(true);
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  clock.want(false);
  CHECK(ticks.load() >= 1);
  CHECK(clock.frames() == 0);
}
