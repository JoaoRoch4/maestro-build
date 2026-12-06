// SPDX-License-Identifier: BSD-3-Clause

// Clang's attributes that maestro names (the user, 2026-12-05: "como foi
// feito no owlview otimize o codigo do maestro com atributos do cpp e
// clang23"), as the OwlView's src/core/threadsafety.h. The thread-safety
// analysis: a member declared MAESTRO_GUARDED_BY(mutex_) and touched without
// that maestro::Mutex held, through a maestro::MutexLock, is a compile error
// (-Werror=thread-safety, cmake/threadsafety.cmake). MAESTRO_LIFETIMEBOUND: a
// view or reference returned of a temporary is a warning. Empty for another
// compiler.

#ifndef MAESTRO_ATTRIBUTES_H
#define MAESTRO_ATTRIBUTES_H

#include <PCH.h>

#include "maestrobase.h"

#if defined(__clang__)
#define MAESTRO_THREAD_ATTRIBUTE(x) __attribute__((x))
#else
#define MAESTRO_THREAD_ATTRIBUTE(x)
#endif

/** A type that is a lock (maestro::Mutex). */
#define MAESTRO_CAPABILITY(x) MAESTRO_THREAD_ATTRIBUTE(capability(x))
/** A type that holds a lock for its lifetime (maestro::MutexLock). */
#define MAESTRO_SCOPED_CAPABILITY MAESTRO_THREAD_ATTRIBUTE(scoped_lockable)
/** A member or global read and written only with lock x held. */
#define MAESTRO_GUARDED_BY(x) MAESTRO_THREAD_ATTRIBUTE(guarded_by(x))
/** A pointer whose pointee is read and written only with lock x held. */
#define MAESTRO_PT_GUARDED_BY(x) MAESTRO_THREAD_ATTRIBUTE(pt_guarded_by(x))
/** A function its caller calls with these locks held. */
#define MAESTRO_REQUIRES(...) \
  MAESTRO_THREAD_ATTRIBUTE(requires_capability(__VA_ARGS__))
/** A function that takes these locks itself: its caller must not hold them. */
#define MAESTRO_EXCLUDES(...) \
  MAESTRO_THREAD_ATTRIBUTE(locks_excluded(__VA_ARGS__))
/** A function that returns with these locks (or this) held. */
#define MAESTRO_ACQUIRE(...) \
  MAESTRO_THREAD_ATTRIBUTE(acquire_capability(__VA_ARGS__))
/** A function that returns with these locks (or this) released. */
#define MAESTRO_RELEASE(...) \
  MAESTRO_THREAD_ATTRIBUTE(release_capability(__VA_ARGS__))

/**
 * A returned reference or view that lives as long as this parameter (or, after
 * a member function's qualifiers, as long as the object): clang warns when the
 * argument is a temporary that dies first (-Wdangling).
 */
#if defined(__clang__)
#define MAESTRO_LIFETIMEBOUND [[clang::lifetimebound]]
#else
#define MAESTRO_LIFETIMEBOUND
#endif

namespace maestro {

/**
 * A std::mutex the analysis knows as a lock. Lockable, so a
 * std::condition_variable_any waits on a MutexLock of it.
 */
class MAESTRO_CAPABILITY("mutex") Mutex : public MaestroBase {
 public:
  Mutex() = default;
  Mutex(const Mutex&) = delete;
  Mutex& operator=(const Mutex&) = delete;

  /** Locks it, as std::mutex::lock(). */
  void lock() MAESTRO_ACQUIRE() { mutex_.lock(); }
  /** Unlocks it, as std::mutex::unlock(). */
  void unlock() MAESTRO_RELEASE() { mutex_.unlock(); }

 private:
  std::mutex mutex_;
};

/**
 * Holds a Mutex from its construction to its end, as std::scoped_lock, and
 * can let it go and take it again, as std::unique_lock, which the analysis
 * doesn't know: a std::condition_variable_any waits on it (unlock, wait,
 * lock), and the analysis sees the lock held across the wait.
 */
class MAESTRO_SCOPED_CAPABILITY MutexLock : public MaestroBase {
 public:
  /** Locks mutex until this goes out of scope. */
  explicit MutexLock(Mutex& mutex) MAESTRO_ACQUIRE(mutex) : mutex_(mutex) {
    mutex_.lock();
  }
  ~MutexLock() MAESTRO_RELEASE() {
    if (held_) mutex_.unlock();
  }
  MutexLock(const MutexLock&) = delete;
  MutexLock& operator=(const MutexLock&) = delete;

  /** Takes the lock again, after unlock(). */
  void lock() MAESTRO_ACQUIRE() {
    mutex_.lock();
    held_ = true;
  }
  /** Lets the lock go before the end of the scope. */
  void unlock() MAESTRO_RELEASE() {
    held_ = false;
    mutex_.unlock();
  }

 private:
  Mutex& mutex_;
  bool held_ = true;
};

}  // namespace maestro

#endif  // MAESTRO_ATTRIBUTES_H
