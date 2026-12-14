/* Gravidar posts, Lua functions: gate.gravidar_posts() arms the read-only rows of the contact changes the
 * radar units post (it rides the unit keying); gravidar_posts_probe(unit, contact) picks a pair to follow;
 * gravidar_posts_status() and gravidar_post_row(index) read them.
 * Module: determinism/scripts/radar/gravidar_posts.h. */

#ifndef X4MP_RUST_GRAVIDAR_POSTS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Turn on ---- */

static int lua_gravidar_posts(lua_State *L) {
    p_lua_pushnumber(L, gpost_arm(InterlockedCompareExchange(&gravidar_key_all, 0, 0) != 0));
    return 1;
}
/* gate.gravidar_posts_probe(unit, contact): 16 hex digits each (saved IDs), before the first admitted
 * frame (diagnostic). */
static int lua_gravidar_posts_probe(lua_State *L) {
    uint64_t v[2] = {0, 0};
    int ok = accept_ui() && !stats.issued;
    for (int a = 0; ok && a < 2; a++) {
        size_t size = 0;
        const char *text = p_lua_tolstring(L, a + 1, &size);
        ok = text && size == 16;
        for (size_t i = 0; ok && i < size; i++) {
            unsigned d = (unsigned)(text[i] >= '0' && text[i] <= '9'   ? text[i] - '0'
                                    : text[i] >= 'a' && text[i] <= 'f' ? text[i] - 'a' + 10
                                                                       : 16);
            if (d > 15) {
                ok = 0;
            } else {
                v[a] = (v[a] << 4) | d;
            }
        }
        if (ok && !v[a]) {
            ok = 0;
        }
    }
    if (ok) {
        gpost_probe_unit = v[0];
        gpost_probe_contact = v[1];
        gpost_probe_runtime = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_gravidar_posts_status(lua_State *L) {
    char out[448];
    out[0] = 0;
    int n = srow_done("gravidar_posts_status", out, sizeof(out),
                      accept_ui() ? gpost_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_gravidar_post_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    static char out[4608];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = gpost_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar_posts/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar_posts/rust_lua.h"
#endif
