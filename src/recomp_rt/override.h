// SPDX-License-Identifier: MIT
// Phase 5: running readable game code (src/game/) in place of generated
// routines. The mechanism itself (cf2rt::Override, Runtime::set_overrides,
// R::ov_enter) is in rt.h; this binds the game routine table to it.
#pragma once

#include "rt.h"

#include <string>

namespace cf2rt {

// Installs the game routines selected by `list` (cf2::game::select_routines:
// "all", a group such as "text" or "card", routine names or hex addresses,
// comma-separated; empty = none) on `rt`, replacing any installed before.
// With `poison`, every register bit a routine's table entry lists as unused
// gets a pseudo-random value after the routine runs, to show the game never
// reads them. Returns false with a message for an unknown item.
bool use_game_code(Runtime &rt, const std::string &list, bool poison, std::string *err);

// The same from the CF2_GAME environment variable (unset or empty = none), for
// apps that have no flag for it. CF2_GAME_POISON=1 turns poisoning on.
bool use_game_code_from_env(Runtime &rt, std::string *err);

} // namespace cf2rt
