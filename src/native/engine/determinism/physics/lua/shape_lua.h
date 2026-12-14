/* Shape (Lua): gate.shape(actor, which), gate.register_dock_collider(slot, anchor, object),
 * gate.shape_lifetime(i) and gate.shape_lifetime_clear() (determinism/physics/shape.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/shape.md */

#ifndef X4MP_RUST_SHAPE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

/* One SHAPE row: a fixture ship's record 0..1, a dock's 0..SHAPE_RECORDS - 1. */
static int lua_shape(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), which = p_lua_tonumber(L, 2);
    if (!shape_installed || GetCurrentThreadId() != ui_thread || !isfinite(actor) || actor < 1 ||
        actor > ACTOR_CAPACITY || floor(actor) != actor ||
        (!actor_is_ship((unsigned)actor) && !(shape_docking && actor_is_dock((unsigned)actor))) ||
        which < 0 || which > (actor_is_dock((unsigned)actor) ? SHAPE_RECORDS - 1 : 1) ||
        floor(which) != which) {
        p_lua_pushnil(L);
        return 1;
    }
    if (which >= 2 && !shape_extra[(unsigned)actor - 13][(unsigned)which - 2].record) {
        p_lua_pushnil(L);
        return 1;
    }
    shape_sample *s = &shape_samples[(unsigned)actor - 1][(unsigned)which];
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_hex64(&row, "time", s->time);
    status_uint(&row, "flag", s->flag);
    status_hex64(&row, "due_before", s->due_before);
    status_hex64(&row, "due_after", s->due_after);
    status_uint(&row, "initialized", s->initialized);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    status_u64(&row, "init_total", s->init_total);
    status_u64(&row, "last_init", s->last_init);
    if (actor_is_dock((unsigned)actor)) {
        status_hex_u64(&row, "component_id", shape_dock_ids[(unsigned)actor - 13]);
        status_hex64(&row, "native_due_after", s->native_due_after);
        status_uint(&row, "forced", s->forced);
    }
    if (which >= 2) {
        status_uint(&row, "scene", ((unsigned)which - 2) / 5);
        status_uint(&row, "layer", ((unsigned)which - 2) % 5);
        status_hex_digits(&row, "body_id", shape_extra[(unsigned)actor - 13][(unsigned)which - 2].body_id, 8);
        status_u64(&row, "total_calls", s->total_calls);
        status_uint(&row, "replaced", shape_extra[(unsigned)actor - 13][(unsigned)which - 2].replaced);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}

/* ---- The docking fixture ---- */

/* The probe binds the two docks by their component IDs, at boot phase 3. */
static int lua_register_dock_collider(lua_State *L) {
    double slot = p_lua_tonumber(L, 1), anchor = p_lua_tonumber(L, 2), object = p_lua_tonumber(L, 3);
    int ok = 0;
    if (stats.active && boot_phase == 3 && shape_docking && wire_pair() &&
        GetCurrentThreadId() == ui_thread && isfinite(slot) && slot >= 1 && slot <= 2 &&
        floor(slot) == slot && isfinite(anchor) && anchor >= 1 && anchor <= 2199023255551.0 &&
        floor(anchor) == anchor && isfinite(object) && object >= 1 && object <= 2199023255551.0 &&
        floor(object) == object) {
        typedef void *(*find_fn)(void *, uint64_t, unsigned);
        void *map = *(void **)(X4P(0x6cf1500));
        find_fn find = (find_fn)(X4P(0xced70));
        if (map) {
            ok = shape_bind_dock((unsigned)slot, find(map, (uint64_t)anchor, 4),
                                 find(map, (uint64_t)object, 4));
        }
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Lifetime rows ---- */

/* i 0: the count of SHAPE_LIFETIME rows; 1..count: one row. */
static int lua_shape_lifetime(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal ||
        ordinal > shape_lifetime_count) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, shape_lifetime_count);
        return 1;
    }
    shape_lifetime *e = &shape_lifetimes[(unsigned)ordinal - 1];
    char out[384];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    status_uint(&row, "id", e->actor);
    status_uint(&row, "which", e->which);
    status_uint(&row, "seen", e->seen);
    status_uint(&row, "initialized", e->initialized);
    status_hex64(&row, "due_before", e->due_before);
    status_key(&row, "before");
    status_append_uint(&row, e->before.present);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, (unsigned long long)(uintptr_t)e->before.record);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, (unsigned long long)(uintptr_t)e->before.holder);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, e->before.body_id, 8);
    status_append_text(&row, ":");
    status_append_hex64(&row, e->before.holder_id);
    status_key(&row, "after");
    status_append_uint(&row, e->after.present);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, (unsigned long long)(uintptr_t)e->after.record);
    status_append_text(&row, ":");
    status_append_hex_u64(&row, (unsigned long long)(uintptr_t)e->after.holder);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, e->after.body_id, 8);
    status_append_text(&row, ":");
    status_append_hex64(&row, e->after.holder_id);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_shape_lifetime_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        shape_lifetime_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/shape/rust_check.h"
#endif
#else
#include "determinism/physics/shape/rust_lua.h"
#endif
