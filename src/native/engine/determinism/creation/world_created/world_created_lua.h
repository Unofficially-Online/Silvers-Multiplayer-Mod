/* World created (Lua): gate.runtime_of, the arming calls created_identities, portable_created and
 * created_load, their status and rows, and the lookups created_identity and created_runtime.
 * Module: determinism/creation/world_created.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/world_created.md */

#ifndef X4MP_RUST_WORLD_CREATED /* the C Lua methods; Rust: rust_lua.h */
/* ---- Portable keys ---- */

/* runtime_of(key): this client's runtime ID (16 hex) of a portable key, or nil.
 * A key is saved, or created with bit 63. A saved key answers the import table's first entry with that ID. */
static int lua_runtime_of(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    uint64_t key = 0, runtime = 0;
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
        key = (key << 4) | d;
    }
    if (key & CREATED_BIT) {
        runtime = created_runtime_of(key);
    } else if (key) {
        runtime = world_identity_runtime_of(
                key); /* the sorted index once sealed (determinism/creation/world_identity.h) */
    }
    if (!runtime) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[17];
    snprintf(out, sizeof(out), "%016llx", (unsigned long long)runtime);
    p_lua_pushlstring(L, out, 16);
    return 1;
}

/* ---- Arming ---- */

/* created_identities(rows): before loading; rows 1 also keeps the CREATED_ROW ring. */
static int lua_created_identities(lua_State *L) {
    double rows = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (rows == 0 || rows == 1) && created_arm(rows == 1));
    return 1;
}
/* portable_created(): after created_identities, before loading; the ordering and keying modules then use
 * created IDs. */
static int lua_portable_created(lua_State *L) {
    p_lua_pushnumber(L, portable_created_arm());
    return 1;
}
/* created_load([min]): after created_identities, before loading.
 * min (native_gate_created_load_stacks, diagnostic): the lowest runtime ID that records its stack. */
static int lua_created_load(lua_State *L) {
    const double min = p_lua_tonumber(L, 1);
    int ok = created_load_arm();
    if (ok && min >= 1.0 && min < 9007199254740992.0) {
        created_stack_sink = crash_note_write;
        if (!created_load_stacks_arm((uint64_t)min)) {
            ok = 0;
        }
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_created_identities_status(lua_State *L) {
    char out[4096];
    out[0] = 0;
    int n = srow_done("created_identities_status", out, sizeof(out),
                      accept_ui() ? created_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_created_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = created_row_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Created IDs ---- */

/* created_identity(runtime ID, decimal as ConvertIDTo64Bit): the created ID as 16 hex, or zeros. */
static int lua_created_identity(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    uint64_t runtime = 0;
    if (!text || !size || size > 20 || !accept_ui()) {
        p_lua_pushnil(L);
        return 1;
    }
    for (size_t i = 0; i < size; i++) {
        unsigned digit = (unsigned)(text[i] - '0');
        if (digit > 9 || runtime > (UINT64_MAX - digit) / 10) {
            p_lua_pushnil(L);
            return 1;
        }
        runtime = runtime * 10 + digit;
    }
    char out[17];
    snprintf(out, sizeof(out), "%016llx", (unsigned long long)created_lookup(runtime));
    p_lua_pushlstring(L, out, 16);
    return 1;
}
/* created_runtime(created ID, 16 hex): the live runtime ID in decimal, or nil. */
static int lua_created_runtime(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    uint64_t id = 0;
    if (!text || size != 16 || !accept_ui()) {
        p_lua_pushnil(L);
        return 1;
    }
    for (size_t i = 0; i < 16; i++) {
        unsigned digit = text[i] >= '0' && text[i] <= '9'   ? (unsigned)(text[i] - '0')
                         : text[i] >= 'a' && text[i] <= 'f' ? (unsigned)(text[i] - 'a' + 10)
                                                            : 16;
        if (digit > 15) {
            p_lua_pushnil(L);
            return 1;
        }
        id = (id << 4) | digit;
    }
    uint64_t runtime = created_runtime_of(id);
    if (!runtime) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[21];
    int n = snprintf(out, sizeof(out), "%llu", (unsigned long long)runtime);
    p_lua_pushlstring(L, out, (size_t)n);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/creation/world_created/rust_check.h"
#endif
#else
#include "determinism/creation/world_created/rust_lua.h"
#endif
