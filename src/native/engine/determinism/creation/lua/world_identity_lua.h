/* World identity (Lua): gate.key_of, the inverse of gate.runtime_of (world_created/world_created_lua.h).
 * Module: determinism/creation/world_identity.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/world_identity.md */

#ifndef X4MP_RUST_WORLD_IDENTITY /* the C Lua methods; Rust: rust_lua.h */
/* key_of(runtime ID, 16 hex): the portable key (16 hex), or nil when the object has none.
 * The Lua-global relay sends component arguments as keys. */
static int lua_key_of(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t runtime = 0, key;
    unsigned klass;
    if (!text || length != 16) {
        p_lua_pushnil(L);
        return 1;
    }
    for (unsigned i = 0; i < 16; i++) {
        char c = text[i];
        unsigned d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 16;
        if (d > 15) {
            p_lua_pushnil(L);
            return 1;
        }
        runtime = (runtime << 4) | d;
    }
    if (!runtime || !(key = world_identity_key(runtime, &klass))) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[17];
    snprintf(out, sizeof(out), "%016llx", (unsigned long long)key);
    p_lua_pushlstring(L, out, 16);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/creation/world_identity/rust_check.h"
#endif
#else
#include "determinism/creation/world_identity/rust_lua.h"
#endif
