// SPDX-License-Identifier: BSD-3-Clause

// stl::HDelegate: a call kept by value and never on the heap (the user,
// 2026-12-07: "crie uma classe HDelegate para ser um wrapper de ponteiro de
// função C sem heap e ser uma biblioteca de signals e slots própria via
// templates"; "elas ficam em ::stl::"). std::function may allocate what it
// calls, which the projects' rules keep out. stl::HTalk (htalk.h) is the
// signals and slots on it. maestro-build and the OwlView keep this file in
// src/stl/, byte for byte the same: change both together.

#ifndef STL_HDELEGATE_H
#define STL_HDELEGATE_H

#include <cassert>
#include <concepts>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
#include <variant>

namespace stl {

/** A call of the function type Signature (`void(int)`): see the one below. */
template <typename Signature>
class HDelegate;

/**
 * A call with the signature `R(Args...)` held in three words, never on the
 * heap. What it calls is erased into a stub (a plain function pointer that
 * knows the real type) and the target the stub reads (an object's address or
 * a C function pointer). Its kinds:
 *
 * - `HDelegate<int(int)>(&twice)`, or a captureless lambda: a C function
 *   pointer chosen at run time (the lambda converts to one).
 * - `HDelegate<int(int)>::of<&twice>()`: a function named at compile time,
 *   which the stub calls directly (the compiler can inline it).
 * - `HDelegate<void(int)>::bind<&Player::seek>(player)`: a member function
 *   on that object, kept by address (a const object takes const members).
 * - `HDelegate<void(int)>::ref(callable)`: a callable kept by address (a
 *   lambda with captures, a functor), which must outlive the delegate.
 *
 * Trivially copyable, and constexpr where C++23 allows: a constant
 * expression can't cast a `void*` back, so a bound member or a referenced
 * callable is called only at run time. Two delegates are equal when they
 * call the same thing on the same target, which is how HTalk finds a slot to
 * disconnect; `of<&f>()` and `HDelegate(&f)` are different kinds, so they
 * differ. An empty delegate (the default, or a null function pointer) is
 * false and must not be called.
 */
template <typename R, typename... Args>
class HDelegate<R(Args...)> {
 public:
  /** The C function pointer of this signature. */
  using Function = R (*)(Args...);

  /** Empty: false, and not callable. */
  constexpr HDelegate() = default;

  /**
   * A C function chosen at run time; a null one makes an empty delegate.
   * Implicit, as a function pointer converts.
   */
  constexpr HDelegate(Function function)  // NOLINT(google-explicit-constructor)
      : target_(function != nullptr ? Target(function) : Target()),
        stub_(function != nullptr ? &call_function : nullptr) {}

  /** A captureless lambda, through its conversion to Function. */
  template <typename F>
    requires(!std::same_as<std::remove_cvref_t<F>, HDelegate> &&
             std::is_convertible_v<F, Function>)
  constexpr HDelegate(F function)  // NOLINT(google-explicit-constructor)
      : HDelegate(static_cast<Function>(function)) {}

  /**
   * The function or captureless lambda F, named at compile time: no target,
   * and the stub calls F itself.
   */
  template <auto F>
    requires std::is_invocable_r_v<R, decltype(F), Args...>
  static constexpr HDelegate of() {
    return HDelegate(Target(), &call_named<F>);
  }

  /** Method (`&Class::member`) on object, kept by its address. */
  template <auto Method, typename C>
    requires std::is_invocable_r_v<R, decltype(Method), C&, Args...>
  static constexpr HDelegate bind(C& object) {
    return HDelegate(
        Target(std::in_place_type<Address<C>>, std::addressof(object)),
        &call_member<Method, C>);
  }
  /** A temporary would be gone before the call. */
  template <auto Method, typename C>
  static HDelegate bind(const C&&) = delete;

  /** callable (a lambda with captures, a functor), kept by its address. */
  template <typename F>
    requires std::is_invocable_r_v<R, F&, Args...>
  static constexpr HDelegate ref(F& callable) {
    return HDelegate(
        Target(std::in_place_type<Address<F>>, std::addressof(callable)),
        &call_ref<F>);
  }
  /** A temporary would be gone before the call. */
  template <typename F>
  static HDelegate ref(const F&&) = delete;

  /** Calls it; it must not be empty. */
  constexpr R operator()(Args... args) const {
    assert(stub_ != nullptr && "an empty HDelegate was called");
    return stub_(target_, std::forward<Args>(args)...);
  }

  /** Whether it calls something. */
  constexpr explicit operator bool() const { return stub_ != nullptr; }

  /** The same call on the same target. */
  constexpr bool operator==(const HDelegate&) const = default;

 private:
  // What the stub reads: nothing (of, or empty), the address of a mutable or
  // a const object (bind, ref), or a C function pointer. A variant and not a
  // void* for all: a function pointer doesn't convert to void* without a
  // reinterpret_cast, and a const object's address doesn't without a
  // const_cast.
  using Target = std::variant<std::monostate, void*, const void*, Function>;
  // The erased call: one per kind and type, chosen by the factories above.
  using Stub = R (*)(const Target&, Args...);
  // How an object of type T is kept: const void* when T is const.
  template <typename T>
  using Address = std::conditional_t<std::is_const_v<T>, const void*, void*>;

  constexpr HDelegate(Target target, Stub stub)
      : target_(target), stub_(stub) {}

  // The object bind or ref kept: a static_cast back from void*, to the type
  // it was converted from.
  template <typename T>
  static constexpr T& object(const Target& target) {
    return *static_cast<T*>(*std::get_if<Address<T>>(&target));
  }

  static constexpr R call_function(const Target& target, Args... args) {
    return std::invoke_r<R>(*std::get_if<Function>(&target),
                            std::forward<Args>(args)...);
  }

  template <auto F>
  static constexpr R call_named(const Target& /*target*/, Args... args) {
    return std::invoke_r<R>(F, std::forward<Args>(args)...);
  }

  template <auto Method, typename C>
  static constexpr R call_member(const Target& target, Args... args) {
    return std::invoke_r<R>(Method, object<C>(target),
                            std::forward<Args>(args)...);
  }

  template <typename F>
  static constexpr R call_ref(const Target& target, Args... args) {
    return std::invoke_r<R>(object<F>(target), std::forward<Args>(args)...);
  }

  Target target_;
  Stub stub_ = nullptr;
};

}  // namespace stl

#endif  // STL_HDELEGATE_H
