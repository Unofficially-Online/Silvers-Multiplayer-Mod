/* Pilot present, Lua surface (players/slots/pilot_present.h): arming the presentation, its walking HUD and
 * cameras and its sound parts, their pause and resume around the probe's frame, and the PLAYER_SOUND row.
 * Turn on: native_gate_pilot_present = true and the sound parts' switches (session defaults).
 * History: docs/native/history/pilot_present.md */

#ifndef X4MP_RUST_PILOT_PRESENT /* the C Lua methods; Rust: rust_lua.h */

#else
#include "players/slots/pilot_present/rust_lua.h"
#endif
#include "players/slots/pilot_present_kept_lua.h"
#ifndef X4MP_RUST_PILOT_PRESENT

#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_present/rust_check.h"
#endif
#endif
