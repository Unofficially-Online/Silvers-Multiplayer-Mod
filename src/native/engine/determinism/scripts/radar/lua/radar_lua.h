/* Radar, Lua functions: the fixture actors' radar event trace. gate.radar(0) answers how many radar event
 * rows wait, radar(n) reads row n and radar_clear() empties them (UI thread).
 * Module: determinism/scripts/radar/radar.h. */

#ifndef X4MP_RUST_RADAR /* the C Lua methods; Rust: rust_lua.h */
static int lua_radar(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, radar_event_count);
        return 1;
    }
    if (ordinal > radar_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    radar_event *e = &radar_events[(unsigned)ordinal - 1];
    char out[256];
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "id", e->actor);
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    status_uint(&row, "source", e->source);
    status_uint(&row, "flags", e->flags);
    status_text(&row, "script", e->script);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_radar_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        radar_event_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/radar/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/radar/rust_lua.h"
#endif
