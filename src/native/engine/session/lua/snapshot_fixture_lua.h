/* Snapshot fixture, Lua surface: gate.snapshot_fixture(manifest) arms it, gate.snapshot_enroll(actor, runtime
 * ID) binds an actor, gate.snapshot_actor(i) reads actor i's row.
 * Turn on: native_gate_snapshot_fixture = the twelve saved IDs (default for the battle snapshot).
 * Module: session/snapshot_fixture.h. History: docs/native/history/snapshot_fixture.md */

#ifndef X4MP_RUST_SNAPSHOT_FIXTURE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

static int lua_snapshot_fixture(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    int pins =
            snapshot_configured ||
            (image &&
             hash_ok(X4P(0xced70), 184, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36") &&
             hash_ok(X4P(0xefb10), 5, "a8adead0a89e8bcc0f6079669194e35b31c483df478a1515e46c55a9cf74fb51"));
    p_lua_pushnumber(L, pins && snapshot_manifest(text, length));
    return 1;
}

/* ---- Actor rows ---- */

static int lua_snapshot_actor(lua_State *L) {
    double number = p_lua_tonumber(L, 1);
    if (!accept_ui() || snapshot_bound != 12 || !isfinite(number) || number < 1 || number > 12 ||
        floor(number) != number) {
        p_lua_pushnil(L);
        return 1;
    }
    unsigned i = (unsigned)number - 1;
    snapshot_fixture_actor *a = &snapshot_actors[i];
    nav_sample *s = &a->first_nav;
    char out[768];
    int n = snprintf(
            out, sizeof(out),
            "id=%u saved=%016llx runtime=%016llx flight=%s bound_tick=%llu prepared_tick=%llu nav_tick=%llu nav_calls=%llu initialized=%u time=%016llx deadline_before=%016llx deadline_after=%016llx rng_before=%016llx rng_after=%016llx",
            i + 1, (unsigned long long)a->saved, (unsigned long long)a->runtime,
            snapshot_flight_kinds[i] ? snapshot_flight_kinds[i] : "disabled",
            (unsigned long long)snapshot_bound_tick, (unsigned long long)snapshot_prepared_tick,
            (unsigned long long)s->tick, (unsigned long long)s->calls, s->initialized,
            (unsigned long long)s->time, (unsigned long long)s->deadline_before,
            (unsigned long long)s->deadline_after, (unsigned long long)s->rng_before,
            (unsigned long long)s->rng_after);
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}

/* ---- Enrolment ---- */

static int lua_snapshot_enroll(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 2, &length);
    uint64_t runtime = 0;
    int ok = accept_ui() && stats.active && isfinite(actor) && actor >= 1 && actor <= 12 &&
             floor(actor) == actor && text && length && length <= 20;
    for (size_t i = 0; ok && i < length; i++) {
        unsigned digit = (unsigned)(text[i] - '0');
        if (digit > 9 || runtime > (UINT64_MAX - digit) / 10) {
            ok = 0;
        } else {
            runtime = runtime * 10 + digit;
        }
    }
    ok = ok && snapshot_enroll((unsigned)actor, runtime);
    if (!ok) {
        InterlockedIncrement64(&snapshot_failures);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/snapshot_fixture/rust_check.h"
#endif
#else
#include "session/snapshot_fixture/rust_lua.h"
#endif
