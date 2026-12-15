/* Gate Lua misc: small gate methods: gate.tick_rate, qpc_us, x4_build, sha256 and frame_timing.
 * The probe sets the step rate, reads a clock, names the X4 build, hashes its state and times frames.
 * Shared by the Windows and the Linux gate (gate.x4_build on Windows only).
 * Always on: gate.tick_rate takes native_gate_tick_hz (session default 30) before gate.boot.
 * History: docs/native/history/gate_lua_misc.md */

#ifndef X4MP_RUST_GATE_LUA_MISC /* the C module; Rust: src/native/rust/engine */
/* Entry points (Lua methods; the probe on the UI thread).
 *   gate.tick_rate(hz, pace)   before gate.boot (core/tick.h gate_tick_configure)
 *   gate.qpc_us()              any time: the performance counter in microseconds
 *   gate.x4_build()            Windows: build number, name, unmapped RVAs (count, first) both ways
 *   gate.sha256(text)          every probe tick: the declared state's digest (digest_hex)
 *   gate.frame_timing()        the FRAME_TIMING row (core/gate_timing.h) */

/* ---- Step rate and clock ---- */

static int lua_tick_rate(lua_State *L) {
    p_lua_pushnumber(L, gate_tick_configure(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2), used));
    return 1;
}
static int lua_qpc_us(lua_State *L) {
    LARGE_INTEGER now, f;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&f);
    p_lua_pushnumber(L, f.QuadPart ? (double)now.QuadPart * 1e6 / (double)f.QuadPart : 0);
    return 1;
}

/* ---- Build ---- */

#if defined(_WIN32) /* the Windows gate's builds (x4/builds.h); the Linux gate has one */
/* Build, mapping misses in both directions and the known patches seen by the pins. */
static int lua_x4_build(lua_State *L) {
    p_lua_pushnumber(L, x4_builds[x4_build].number);
    p_lua_pushlstring(L, x4_builds[x4_build].name, strlen(x4_builds[x4_build].name));
    p_lua_pushnumber(L, (double)x4_unmapped);
    p_lua_pushnumber(L, (double)x4_unmapped_first);
    p_lua_pushnumber(L, (double)x4_unmapped_back);
    p_lua_pushnumber(L, (double)x4_unmapped_back_first);
    char foreign[256];
    int seen = foreign_status(foreign, sizeof(foreign));
    p_lua_pushnumber(L, (double)seen);
    p_lua_pushlstring(L, foreign, strlen(foreign));
    return 8;
}
#endif

/* ---- Digest and frame timing ---- */

static int lua_sha256(lua_State *L) {
    size_t length = 0;
    const char *data = p_lua_tolstring(L, 1, &length);
    char out[65];
    if (data && digest_hex(data, length, out)) {
        p_lua_pushlstring(L, out, 64);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_frame_timing(lua_State *L) {
    char out[1024];
    int n = accept_ui() ? frame_timing_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/gate_lua_misc/rust_check.h"
#endif
#else
#include "core/gate_lua_misc/rust.h"
#endif
