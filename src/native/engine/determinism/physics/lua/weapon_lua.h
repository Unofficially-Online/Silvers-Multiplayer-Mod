/* Weapon (Lua): gate.register_weapon(id, actor, slot) and gate.weapon(actor, slot)
 * (determinism/physics/weapon.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/weapon.md */

#ifndef X4MP_RUST_WEAPON /* the C Lua methods; Rust: rust_lua.h */
/* ---- The fixture guns ---- */

/* The probe registers each fixture gun by its component ID, its actor and its slot. */
static int lua_register_weapon(lua_State *L) {
    double number = p_lua_tonumber(L, 1), actor = p_lua_tonumber(L, 2), slot = p_lua_tonumber(L, 3);
    int ok = 0;
    if (stats.active && weapon_installed && GetCurrentThreadId() == ui_thread && isfinite(number) &&
        number >= 1 && number <= 2199023255551.0 && floor(number) == number && actor_number_is_ship(actor) &&
        slot >= 1 && slot <= WEAPON_SLOTS && floor(slot) == slot &&
        hash_ok(X4P(0xced70), 32, "de126e38d2532250fc386f851f355cdb4812bf6b4507ace0549728e27505f268")) {
        typedef void *(*find_fn)(void *, uint64_t, unsigned);
        void *map = *(void **)(X4P(0x6cf1500));
        void *object = map ? ((find_fn)(X4P(0xced70)))(map, (uint64_t)number, 4) : NULL;
        ok = weapon_register(object, (uint64_t)number, (unsigned)actor, (unsigned)slot);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Rows ---- */

/* A fixture gun's Move calls and its RNG word before and after. */
static int lua_weapon(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), slot = p_lua_tonumber(L, 2);
    if (!weapon_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) || slot < 1 ||
        slot > WEAPON_SLOTS || floor(slot) != slot) {
        p_lua_pushnil(L);
        return 1;
    }
    weapon_sample *s = &weapon_samples[(unsigned)actor - 1][(unsigned)slot - 1];
    char out[256];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/weapon/rust_check.h"
#endif
#else
#include "determinism/physics/weapon/rust_lua.h"
#endif
