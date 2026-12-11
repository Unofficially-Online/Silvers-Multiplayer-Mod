/* Crash note, Lua surface: gate.crash_note(note path, log path) (diagnostics/crash_note.h), asked as soon as
 * the gate is loaded; with it the player-gone guard (players/player_gone.h).
 * Turn on: native_gate_crash_note (on in every session).
 * History: docs/native/history/crash_note.md */

#ifndef X4MP_RUST_CRASH_NOTE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.crash_note(note path, debug log path or nil): an unhandled exception writes one CRASH line there
 * before X4's own crash handling (diagnostics/crash_note.h). 1, or 0 for a bad path. Asked as soon as the
 * gate is loaded, so no accept_ui. With it the player-gone guard (players/player_gone.h), once X4 is
 * verified. */
static int lua_crash_note(lua_State *L) {
    const char *note = p_lua_tolstring(L, 1, NULL), *log = p_lua_tolstring(L, 2, NULL);
    const int armed = crash_note_arm(note, log);
    if (armed) {
        pgone_install();
    }
    p_lua_pushnumber(L, armed);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/crash_note/rust_check.h"
#endif
#else
#include "diagnostics/crash_note/rust_lua.h"
#endif
