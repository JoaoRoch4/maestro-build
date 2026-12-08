// SPDX-License-Identifier: BSD-3-Clause

// stl::HTalk: signals and slots of our own, on stl::HDelegate (the user,
// 2026-12-07: "ser uma biblioteca de signals e slots própria via templates",
// "a dos sigs e slots deixe HTalk", "elas ficam em ::stl::"). No heap: the
// slots live in the HTalk itself. maestro-build and the OwlView keep this
// file in src/stl/, byte for byte the same: change both together.

#ifndef STL_HTALK_H
#define STL_HTALK_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <type_traits>

#include "hdelegate.h"

namespace stl {

/** A signal of the function type Signature (`void(int)`): see the one below. */
template <typename Signature, std::size_t Capacity = 8>
class HTalk;

/**
 * A signal: say(args...) calls every slot connected, in the order they were
 * connected. The slots are HDelegates kept in place, at most Capacity of
 * them, so connecting never allocates; a full HTalk refuses the next one.
 *
 * A slot may connect or disconnect slots while say() runs: say() calls the
 * slots that were connected when it began, less those disconnected since
 * (their objects may be gone). It must not destroy the HTalk itself. Not for
 * several threads at once: share one under a lock. The member is say() and
 * not emit(), which Qt keeps as a macro, and nothing here is named slots or
 * signals, for the same reason: the file compiles beside Qt's headers.
 */
template <typename... Args, std::size_t Capacity>
class HTalk<void(Args...), Capacity> {
  // Every slot gets the same arguments, so none can be moved from.
  static_assert((!std::is_rvalue_reference_v<Args> && ...),
                "HTalk: an argument T&& would be moved into the first slot");

 public:
  /** What a slot is. */
  using Slot = HDelegate<void(Args...)>;

  /** Connects slot after the others; false when it is empty or HTalk full. */
  [[nodiscard]] constexpr bool connect(Slot slot) {
    if (!slot || count_ == Capacity) return false;
    slots_[count_++] = slot;
    return true;
  }

  /** Connects the function F, named at compile time (Slot::of). */
  template <auto F>
  [[nodiscard]] constexpr bool connect() {
    return connect(Slot::template of<F>());
  }

  /** Connects Method on object (Slot::bind), which must outlive it. */
  template <auto Method, typename C>
  [[nodiscard]] constexpr bool connect(C& object) {
    return connect(Slot::template bind<Method>(object));
  }

  /** Disconnects slot (the first equal one); false when it wasn't there. */
  constexpr bool disconnect(const Slot& slot) {
    const auto end = slots_.begin() + count_;
    const auto found = std::ranges::find(slots_.begin(), end, slot);
    if (found == end) return false;
    std::ranges::move(found + 1, end, found);  // The order stays.
    slots_[--count_] = Slot();
    ++removals_;
    return true;
  }

  /** Disconnects the function F (connect<F>()). */
  template <auto F>
  constexpr bool disconnect() {
    return disconnect(Slot::template of<F>());
  }

  /** Disconnects Method on object (connect<Method>(object)). */
  template <auto Method, typename C>
  constexpr bool disconnect(C& object) {
    return disconnect(Slot::template bind<Method>(object));
  }

  /** Disconnects every slot. */
  constexpr void clear() {
    slots_ = {};
    count_ = 0;
    ++removals_;
  }

  /** Calls every slot connected, in order, with args. */
  constexpr void say(Args... args) const {
    // A copy: a slot that connects or disconnects doesn't move the ones
    // still to be called. Capacity times three words, on the stack.
    const std::array<Slot, Capacity> pending = slots_;
    const std::size_t count = count_;
    const std::size_t removals = removals_;
    for (std::size_t i = 0; i < count; ++i) {
      // Only after a disconnect during this call is a slot looked up again:
      // its object may be gone.
      if (removals_ != removals && !connected(pending[i])) continue;
      pending[i](args...);
    }
  }

  /** say(args...). */
  constexpr void operator()(Args... args) const { say(args...); }

  /** Whether slot is connected. */
  constexpr bool connected(const Slot& slot) const {
    return std::ranges::contains(slots_.begin(), slots_.begin() + count_, slot);
  }

  /** How many slots are connected. */
  constexpr std::size_t size() const { return count_; }

  /** Whether none is. */
  constexpr bool empty() const { return count_ == 0; }

  /** How many fit. */
  static constexpr std::size_t capacity() { return Capacity; }

 private:
  std::array<Slot, Capacity> slots_{};
  std::size_t count_ = 0;
  // Counts the disconnects, so say() knows when one happened during it.
  std::size_t removals_ = 0;
};

}  // namespace stl

#endif  // STL_HTALK_H
