/* Sample profile, Lua surface: gate.sample_profile(ms) arms the sampler; gate.sample_profile_status() and
 * gate.sample_profile_row(i) read it; spike rows and the sampled thread are chosen here too.
 * Turn on: native_gate_sample_profile = period in ms, 1..50 (diagnostic, off by default).
 * Module: diagnostics/census/sample_profile.h. History: docs/native/history/sample_profile.md */

#ifndef X4MP_RUST_SAMPLE_PROFILE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

static int lua_sample_profile(lua_State *L) {
    double ms = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(ms) && ms >= 1 && ms <= 50 && floor(ms) == ms && sprof_arm((unsigned)ms));
    return 1;
}
static int lua_sample_profile_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("sample_profile_status", out, sizeof(out),
                      accept_ui() ? sprof_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Spike rows ---- */

/* gate.sample_spike_ms(S): spike rows from S ms on (after gate.sample_profile).
 * gate.sample_spike(): the next spike row, or nil. */
static int lua_sample_spike_ms(lua_State *L) {
    double ms = p_lua_tonumber(L, 1);
    int ok = sprof_armed && isfinite(ms) && ms >= 1 && ms <= 10000 && floor(ms) == ms;
    if (ok) {
        sprof_spike_us = (uint64_t)ms * 1000u;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_sample_spike(lua_State *L) {
    char out[2048];
    int n = accept_ui() ? sprof_spike_row(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Rows ---- */

static int lua_sample_profile_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[192];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 65536 && floor(index) == index) {
        n = sprof_row((unsigned)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- The sampled thread ---- */

/* gate.sample_profile_thread(name): the sampler follows the region ('region') or the mass traffic ('traffic')
 * thread instead of the MoveWorker; 1 when taken (the sampler armed, a known name). */
static DWORD sprof_pass_thread(mt_pass *p, int *busy) {
    unsigned char *const task = mt_task(p);
    *busy = task && !*(volatile unsigned char *)(task + p->ready);
    return p->thread_id;
}
static DWORD sprof_region_thread(int *busy) {
    return sprof_pass_thread(&mt_region, busy);
}
static DWORD sprof_traffic_thread(int *busy) {
    return sprof_pass_thread(&mt_traffic, busy);
}
static int sprof_thread_arm(const char *name) {
    if (!sprof_armed || !name) {
        return 0;
    }
    if (!strcmp(name, "region")) {
        sprof_other = sprof_region_thread;
    } else if (!strcmp(name, "traffic")) {
        sprof_other = sprof_traffic_thread;
    } else {
        return 0;
    }
    return 1;
}
static int lua_sample_profile_thread(lua_State *L) {
    size_t n = 0;
    const char *name = p_lua_tolstring(L, 1, &n);
    p_lua_pushnumber(L, name && n < 16 && sprof_thread_arm(name));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/census/sample_profile/rust_check.h"
#endif
#else
#include "diagnostics/census/sample_profile/rust_lua.h"
#endif
