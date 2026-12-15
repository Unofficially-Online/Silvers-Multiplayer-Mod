/* Cache prefetch, Lua surface: gate.cache_prefetch(k) (the lookahead in children 1..15, 0 off; true when it stands
 * so), gate.cache_prefetch_status() (the CACHE_PREFETCH row). The C build has no cache prefetch: nil. Module:
 * presentation/render/cache_prefetch.h. */

#ifndef X4MP_RUST_CACHE_PREFETCH /* the C Lua methods; Rust: rust_lua.h */
static int lua_cache_prefetch(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
static int lua_cache_prefetch_status(lua_State *L) {
    p_lua_pushnil(L);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/cache_prefetch/rust_check.h"
#endif
#else
#include "presentation/render/cache_prefetch/rust_lua.h"
#endif
