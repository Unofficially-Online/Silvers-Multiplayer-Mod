/* Bullet (Lua): gate.bullet(i) and gate.bullet_clear(), the fixture guns' bullet rows
 * (determinism/physics/bullet.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/bullet.md */

#ifndef X4MP_RUST_BULLET /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

/* i 0: the count of recorded bullets; 1..count: one bullet as text. */
static int lua_bullet(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, bullet_event_count);
        return 1;
    }
    if (ordinal > bullet_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    bullet_event *e = &bullet_events[(unsigned)ordinal - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "id", e->actor);
    status_uint(&row, "slot", e->slot);
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "spawn", e->spawn);
    status_u64(&row, "call", e->call);
    status_uint(&row, "created", e->created);
    status_hex64(&row, "rng_before", e->before);
    status_hex64(&row, "rng_after", e->after);
    status_hex64(&row, "check_before", e->check_before);
    status_hex64(&row, "check_after", e->check_after);
    status_int(&row, "hits_before", e->hits_before);
    status_int(&row, "hits_after", e->hits_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_bullet_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        bullet_event_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/bullet/rust_check.h"
#endif
#else
#include "determinism/physics/bullet/rust_lua.h"
#endif
