// SPDX-License-Identifier: BSD-3-Clause

// A visitor made of lambdas, one per alternative of a std::variant (the
// user, 2026-12-06: "em vez de else if usa std variant"): a choice among
// kinds is a variant of small structs, and what each kind does is one
// lambda here, which std::visit picks by the type. The compiler refuses a
// visit that forgets a kind, where an else-if chain would fall through.
//
//   std::visit(Overloaded{
//       [](const Back&) { ... },
//       [](const Exit&) { ... },
//   }, command);

#ifndef MAESTRO_OVERLOADED_H
#define MAESTRO_OVERLOADED_H

namespace maestro {

/** Every lambda's operator() in one type (C++20 deduces Fs from them). */
template <class... Fs>
struct Overloaded : Fs... {
  using Fs::operator()...;
};

}  // namespace maestro

#endif  // MAESTRO_OVERLOADED_H
