/* Pilot start, Lua surface: gate.pilot_slot_start_foot(...) and gate.pilot_slot_start_suit(slot, home)
 * (players/slots/pilot_start.h): where a continued session's slot 2..N was saved, before its first seat.
 * Turn on: always, from the save.
 * History: docs/native/history/pilot_start.md */

#ifndef X4MP_RUST_PILOT_START /* the C Lua methods; Rust: rust_lua.h */
/* ---- A continued session's slot start ---- */

/* gate.pilot_slot_start_foot(slot, room, x, y, z, forward x, forward z[, post]) and
 * gate.pilot_slot_start_suit(slot, home): a continued session's slot 2..N saved on foot in that room (post:
 * at that secondary post of the ship there), or out in the suit that is its hull. room, home: saved IDs, 16
 * hex digits (home '': none). Before its first seat, with the modules that do it armed; 1 kept. */
static int pstart_hex(const char *text, uint64_t *out) {
    uint64_t v = 0;
    unsigned n = 0;
    for (; text && text[n] && n < 17; n++) {
        const char c = text[n];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return 0;
        }
        v = v << 4 | (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    *out = v;
    return n == 16 && v;
}
static unsigned pstart_lua_slot(lua_State *L) {
    const double slot = p_lua_tonumber(L, 1);
    if (!accept_ui() || !pdeath_armed || !pfslot_armed || !isfinite(slot) || floor(slot) != slot ||
        slot < 2 || slot > PILOT_SLOTS) {
        return 0;
    }
    return pslots[(unsigned)slot].seated || pstart[(unsigned)slot].kind ? 0 : (unsigned)slot;
}
static int lua_pilot_slot_start_foot(lua_State *L) {
    const unsigned k = pstart_lua_slot(L);
    const char *room = p_lua_tolstring(L, 2, NULL), *post = p_lua_tolstring(L, 8, NULL);
    pstart_slot p = {PSTART_FOOT, 0, {0}, {0}};
    int ok = k && pstart_hex(room, &p.id);
    if (post && *post) {
        if (strlen(post) > PSLOT_POST_NAME_MAX || !(*post >= 'a' && *post <= 'z')) {
            ok = 0;
        } else {
            for (size_t i = 0; post[i]; i++) {
                if (!((post[i] >= 'a' && post[i] <= 'z') || (post[i] >= '0' && post[i] <= '9') ||
                      post[i] == '_')) {
                    ok = 0;
                }
                p.post[i] = post[i];
            }
        }
    }
    for (unsigned i = 0; i < 5; i++) {
        const double v = p_lua_tonumber(L, (int)i + 3);
        if (!isfinite(v) || fabs(v) > (i < 3 ? 100000.0 : 1.0)) {
            ok = 0;
        } else {
            p.place[i] = (float)v;
        }
    }
    if (ok) {
        pstart[k] = p;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_pilot_slot_start_suit(lua_State *L) {
    const unsigned k = pstart_lua_slot(L);
    const char *home = p_lua_tolstring(L, 2, NULL);
    pstart_slot p = {PSTART_SUIT, 0, {0}, {0}};
    const int ok = k && home && (!*home || pstart_hex(home, &p.id));
    if (ok) {
        pstart[k] = p;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/slots/pilot_start/rust_check.h"
#endif
#else
#include "players/slots/pilot_start/rust_lua.h"
#endif
