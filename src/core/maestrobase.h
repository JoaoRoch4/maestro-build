// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MAESTROBASE_H
#define MAESTRO_MAESTROBASE_H

namespace maestro {

/**
 * The root of every class of maestro, as AppBase (src/appbase.h) is the
 * app's (the user, 2026-12-01: "crie uma classe pai vazia como no
 * multimídia"): empty, so what all of them share has one place to go.
 * main.cpp holds one instance (Maestro) and one call; everything else is a
 * class under this one (the user, same day: "o resto tudo vira classe e
 * herança").
 *
 * The structs (Settings, Config, Target, OptionSpec, the commands) and the
 * value types compared with a defaulted == (Options) stay without it: a
 * base would take the first value of their brace initializers, and turn
 * their defaulted == into a deleted one.
 *
 * Without a virtual function, so it adds no vtable: nothing is ever
 * deleted through a MaestroBase*. Empty, it usually adds no size either,
 * but not when a class's first member derives from it too: two
 * MaestroBase subobjects can't share an address.
 */
class MaestroBase {};

}  // namespace maestro

#endif  // MAESTRO_MAESTROBASE_H
