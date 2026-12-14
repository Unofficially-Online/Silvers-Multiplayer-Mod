/* Flight (Lua): gate.flight, gate.avoidance, gate.nav_probes, gate.flight_faults and gate.flight_fault_row
 * (determinism/flight/flight.h). The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread:
 * the fixture rows every traced tick, the fault rows as they come. core/gate.c includes this file where these
 * functions stood in the unit.
 * History: docs/native/history/flight.md */

#ifndef X4MP_RUST_FLIGHT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Fixture rows (diagnostic) ---- */

/* gate.flight(actor): fixture ship actor's last steering update, the FLIGHT row; nil when not installed. */
static int lua_flight(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if (!flight_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    flight_sample *s = &flight_samples[(unsigned)actor - 1];
    char out[8192];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_u64(&row, "cheap", s->cheap);
    status_u64(&row, "applied_cheap", s->applied_cheap);
    status_hex_digits(&row, "dt", s->dt, 8);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    status_key(&row, "before");
    for (unsigned i = 0; i < 24; i++) {
        status_append_hex_digits(&row, s->before[i], 8);
    }
    status_key(&row, "after");
    for (unsigned i = 0; i < 24; i++) {
        status_append_hex_digits(&row, s->after[i], 8);
    }
    status_hex_u64(&row, "behaviour", s->behaviour_rva);
    status_key(&row, "model");
    for (unsigned i = 0; i < 0x3a0 / 4; i++) {
        status_append_hex_digits(&row, s->model_before[i], 8);
    }
    status_key(&row, "limits");
    for (unsigned i = 0; i < 0x60 / 4; i++) {
        status_append_hex_digits(&row, s->agent_limits[i], 8);
    }
    status_key(&row, "input");
    for (unsigned i = 0; i < 0x1a0 / 4; i++) {
        status_append_hex_digits(&row, s->slot_before[i], 8);
    }
    status_key(&row, "params");
    for (unsigned i = 0; i < 0x1a0 / 4; i++) {
        status_append_hex_digits(&row, s->params_before[i], 8);
    }
    status_hex64(&row, "time", s->time_bits);
    status_hex64(&row, "tls_time", s->tls_time);
    status_uint(&row, "tls_view", s->tls_view);
    status_key(&row, "flags");
    status_append_uint(&row, s->last_cheap);
    status_append_text(&row, "/");
    status_append_uint(&row, s->last_player);
    status_key(&row, "seq");
    status_append_u64(&row, s->seq_in);
    status_append_text(&row, "/");
    status_append_u64(&row, s->seq_out);
    status_uint(&row, "thread", s->thread);
    status_key(&row, "banks");
    status_append_uint(&row, s->bank_read);
    status_append_text(&row, "/");
    status_append_uint(&row, s->bank_write);
    status_hex_u64(&row, "slot", s->slot_rel);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
/* gate.avoidance(actor, phase): the obstacles fixture ship actor's update saw, phase 0 before it and 1 after
 * (the AVOIDANCE row); nil when not installed. */
static int lua_avoidance(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), phase = p_lua_tonumber(L, 2);
    if (!flight_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) || phase < 0 ||
        phase > 1 || floor(phase) != phase) {
        p_lua_pushnil(L);
        return 1;
    }
    flight_sample *s = &flight_samples[(unsigned)actor - 1];
    unsigned p = (unsigned)phase;
    char out[FLIGHT_OBSTACLES * 256 + 256];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_uint(&row, "phase", p);
    status_hex64(&row, "time", s->avoidance_time[p]);
    status_uint(&row, "count", s->avoidance_count[p]);
    status_u64(&row, "failures", flight_failures);
    status_key(&row, "entries");
    for (unsigned j = 0; j < s->avoidance_count[p]; j++) {
        for (unsigned i = 0; i < 0x80 / 4; i++) {
            status_append_hex_digits(&row, s->avoidance[p][j][i], 8);
        }
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
/* gate.nav_probes(actor): fixture ship actor's obstacle probes as the avoidance reads them (the PROBES row):
 * the 18 probe ranges, the read selector and both banks of 18 probe vectors. Read only; the Linux gate prints
 * the same text (linux/gate_battle.h). */
static int lua_nav_probes(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    unsigned char *object, *controller = NULL, *agent = NULL;
    uint64_t id;
    uint32_t ranges[18], banks[2][72];
    unsigned index = 0;
    if (!stats.active || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) ||
        !(object = actor_components[(unsigned)actor - 1]) || !read_local(object + 8, &id, 8) ||
        id != actor_ids[(unsigned)actor - 1] || !read_local(object + 0x200, &controller, 8) || !controller ||
        !read_local(controller + 0x40, &agent, 8) || !agent ||
        !read_local(X4P(X4_RVA_PATHING_MANAGER_STATE_BUFFER_INDEX_READ), &index, 4) ||
        !read_local(agent + 0x6e0, ranges, sizeof(ranges)) ||
        !read_local(agent + 0x730, banks, sizeof(banks))) {
        p_lua_pushnil(L);
        return 1;
    }
    char out[2048];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", stats.issued);
    status_uint(&row, "read", index);
    status_key(&row, "ranges");
    for (unsigned i = 0; i < 18; i++) {
        status_append_hex_digits(&row, ranges[i], 8);
    }
    for (unsigned b = 0; b < 2; b++) {
        status_key_indexed(&row, "bank", b);
        for (unsigned i = 0; i < 72; i++) {
            status_append_hex_digits(&row, banks[b][i], 8);
        }
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}

/* ---- Faults ---- */

/* gate.flight_faults(): the fault status (flight_fault_status), or nil. */
static int lua_flight_faults(lua_State *L) {
    char out[512];
    int n = accept_ui() ? flight_fault_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.flight_fault_row(index): fault row index of the ring, or nil when there is none yet. */
static int lua_flight_fault_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < FLIGHT_FAULT_RING && floor(index) == index) {
        n = flight_fault_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/flight/flight/rust_check.h"
#endif
#else
#include "determinism/flight/flight/rust_lua.h"
#endif
