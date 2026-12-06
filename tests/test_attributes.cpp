// SPDX-License-Identifier: BSD-3-Clause

// What the thread-safety analysis can't see (src/core/attributes.h): a
// MutexLock really locks, lets go and takes the lock again, and a
// std::condition_variable_any waits on one. The analysis itself is proved at
// the configure (cmake/threadsafety.cmake).

#include <PCH.h>

#include "attributes.h"

using maestro::Mutex;
using maestro::MutexLock;

namespace {

// A counter shared by threads, the way maestro's are written.
struct Shared {
  Mutex mutex;
  std::condition_variable_any wake;
  int value MAESTRO_GUARDED_BY(mutex) = 0;
  bool go MAESTRO_GUARDED_BY(mutex) = false;
};

}  // namespace

TEST_CASE("a MutexLock keeps the others out until its scope ends",
          "[attributes]") {
  Shared shared;
  constexpr int kThreads = 4;
  constexpr int kEach = 1000;
  {
    std::vector<std::jthread> threads;
    for (int i = 0; i < kThreads; ++i) {
      threads.emplace_back([&shared] {
        for (int j = 0; j < kEach; ++j) {
          const MutexLock lock(shared.mutex);
          // A read and a write apart: lost updates without the lock.
          const int seen = shared.value;
          std::this_thread::yield();
          shared.value = seen + 1;
        }
      });
    }
  }
  const MutexLock lock(shared.mutex);
  CHECK(shared.value == kThreads * kEach);
}

TEST_CASE("a condition_variable_any waits on a MutexLock", "[attributes]") {
  Shared shared;
  std::jthread waiter([&shared] {
    MutexLock lock(shared.mutex);
    shared.wake.wait(
        lock, [&shared]() MAESTRO_REQUIRES(shared.mutex) { return shared.go; });
    // Woken with the lock held again.
    shared.value = 1;
  });
  {
    MutexLock lock(shared.mutex);
    shared.go = true;
  }
  shared.wake.notify_all();
  waiter.join();
  const MutexLock lock(shared.mutex);
  CHECK(shared.value == 1);
}

TEST_CASE("a MutexLock lets go and takes the lock again", "[attributes]") {
  Shared shared;
  MutexLock lock(shared.mutex);
  shared.value = 1;
  lock.unlock();
  // Another thread gets in while it's let go.
  std::jthread([&shared] {
    const MutexLock other(shared.mutex);
    shared.value = 2;
  }).join();
  lock.lock();
  CHECK(shared.value == 2);
}
