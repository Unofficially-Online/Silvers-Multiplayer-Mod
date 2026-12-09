/* Gravidar, Lua functions: gate.gravidar_key() and gravidar_time() arm the keyed applies and the time sync
 * before the load; gravidar_overlap([mode]) arms the overlap; gravidar_watch(...) is the contact watch;
 * gravidar(actor) and gravidar_contacts(actor, stage) read a fixture actor's samples.
 * Module: determinism/scripts/radar/gravidar.h. */

#ifndef X4MP_RUST_GRAVIDAR /* the C Lua methods; Rust: rust_lua.h */
/* ---- Keys and time ---- */

static int lua_gravidar_key(lua_State *L) {
    p_lua_pushnumber(L, gravidar_key_arm());
    return 1;
}
static int lua_gravidar_time(lua_State *L) {
    p_lua_pushnumber(L, gravidar_time_arm());
    return 1;
}
static int lua_gravidar_key_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("gravidar_key_status", out, sizeof(out),
                      accept_ui() ? gravidar_key_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Contact watch (diagnostic) ---- */

/* Read-only Gravidar contact watch (native_gate_gravidar_watch), rides the unit keying. */
static int lua_gravidar_watch(lua_State *L) {
    size_t size = 0;
    const char *text = p_lua_tolstring(L, 1, &size);
    double slot = p_lua_tonumber(L, 2);
    int ok = accept_ui() && gravidar_key_all && isfinite(slot) && slot >= 1 && slot <= GRAVIDAR_WATCH_MAX &&
             floor(slot) == slot && gravidar_watch_add(text, size, (unsigned)slot);
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_gravidar_watch_row(lua_State *L) {
    uint64_t index;
    char out[256];
    int n = accept_ui() && lua_index_arg(L, 1, &index) ? gravidar_watch_row_text(index, out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_gravidar_watch_set(lua_State *L) {
    static char out[6144];
    uint64_t index, set;
    int n = accept_ui() && lua_index_arg(L, 1, &index) && lua_index_arg(L, 2, &set) && set <= 7
                    ? gravidar_watch_set_text(index, (unsigned)set, out, sizeof(out))
                    : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_gravidar_watch_status(lua_State *L) {
    char out[256];
    int n = accept_ui() ? gravidar_watch_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Overlap ---- */

/* gate.gravidar_overlap([mode]): native_gate_gravidar_overlap, mode 'early' (also when none is given),
 * 'pass', 'before', 'after' or 'shadow'; before the first admitted frame. */
static int lua_gravidar_overlap(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    size_t first_length = 0;
    const char *first = p_lua_tolstring(L, 2, &first_length); /* 'first': native_gate_gravidar_first */
    int ok = accept_ui() && (!first || (first_length == 5 && !memcmp(first, "first", 5))) &&
             gravidar_overlap_arm(gravidar_overlap_mode_of(text, length));
    if (ok && first) {
        ok = gravidar_first_arm();
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_gravidar_overlap_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("gravidar_overlap_status", out, sizeof(out),
                      accept_ui() ? gravidar_overlap_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Fixture actors' samples ---- */

static int lua_gravidar(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if ((!gravidar_installed && !gravidar_restored) || GetCurrentThreadId() != ui_thread ||
        !isfinite(actor) || !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    gravidar_sample *s = &gravidar_samples[(unsigned)actor - 1];
    char out[384];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_hex64(&row, "time", s->time);
    status_key(&row, "before");
    status_append_hex64(&row, s->before[0]);
    status_append_text(&row, ",");
    status_append_hex64(&row, s->before[1]);
    status_append_text(&row, ",");
    status_append_hex64(&row, s->before[2]);
    status_key(&row, "after");
    status_append_hex64(&row, s->after[0]);
    status_append_text(&row, ",");
    status_append_hex64(&row, s->after[1]);
    status_append_text(&row, ",");
    status_append_hex64(&row, s->after[2]);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_gravidar_contacts(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), stage = p_lua_tonumber(L, 2);
    if ((!gravidar_installed && !gravidar_restored) || GetCurrentThreadId() != ui_thread ||
        !isfinite(actor) || !actor_number_is_ship(actor) || !isfinite(stage) || stage < 1 || stage > 8 ||
        floor(stage) != stage) {
        p_lua_pushnil(L);
        return 1;
    }
    gravidar_sample *s = &gravidar_samples[(unsigned)actor - 1];
    gravidar_contacts *v = &s->contacts[(unsigned)stage - 1];
    char out[8192];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_uint(&row, "stage", (unsigned)stage);
    status_uint(&row, "present", v->present);
    status_uint(&row, "count", v->count);
    status_key(&row, "ids");
    if (!v->count) {
        status_append_text(&row, "-");
    }
    for (unsigned i = 0; i < v->count; i++) {
        unsigned mapped = 0;
        for (unsigned j = 0; j < ACTOR_CAPACITY; j++) {
            if (actor_ids[j] && actor_ids[j] == v->ids[i]) {
                mapped = j + 1;
                break;
            }
        }
        status_append_text(&row, i ? "," : "");
        status_append_hex64(&row, v->ids[i]);
        status_append_text(&row, "/");
        status_append_uint(&row, mapped);
        if (!status_fits(&row)) {
            p_lua_pushnil(L);
            return 1;
        }
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/radar/gravidar/rust_check.h"
#endif
#else
#include "determinism/scripts/radar/gravidar/rust_lua.h"
#endif
