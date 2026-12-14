/* Gate Lua inputs: the input fields of gate.poll() for the session probe.
 * They hand the probe every client's sealed inputs of the admitted step, the wire version and client count.
 * Shared by the Windows and the Linux gate; called from lua_poll.
 * Always on: input1/input2 (protocol 2), the list s.inputs (protocol 3), plus the window (protocols 4, 5).
 * History: docs/native/history/gate_lua_inputs.md */

#ifndef X4MP_RUST_GATE_LUA_INPUTS /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   push_inputs(L)   lua_poll (core/gate.c, linux/gate_linux.c): UI thread, each probe tick after a step
 * The poll table's keys are an interface the probe reads: wire_version, clients, input1 and input2
 * (protocol 2), inputs (protocol 3 on), then adapt_push's fields (protocol 5) or lookahead and inputs_tick
 * (protocol 4). */

/* ---- Poll input fields ---- */

static void push_inputs(lua_State *L) {
    p_lua_pushnumber(L, wire_version);
    p_lua_setfield(L, -2, "wire_version");
    p_lua_pushnumber(L, wire_clients);
    p_lua_setfield(L, -2, "clients");
    if (wire_version == 2) {
        p_lua_pushlstring(L, inputs[0], 8);
        p_lua_setfield(L, -2, "input1");
        p_lua_pushlstring(L, inputs[1], 8);
        p_lua_setfield(L, -2, "input2");
    }
    if (!p_lua_rawseti) {
        return;
    }
    p_lua_createtable(L, (int)wire_clients, 0);
    for (unsigned i = 0; i < wire_clients; i++) {
        const char *value = wire_version == 3 ? blob_inputs[i] : inputs[i];
        p_lua_pushlstring(L, value, strlen(value));
        p_lua_rawseti(L, -2, (int)i + 1);
    }
    p_lua_setfield(L, -2, "inputs");
#ifdef LOCKSTEP_ADAPTIVE
    if (wire_adaptive) {
        adapt_push(L);
        return;
    }  /* protocol 5: core/net/lua/adaptive_lua.h */
#endif
    /* Protocol 4: s.inputs were sealed at tick issued-1-k (s.inputs_tick; absent while issued <= k). */
    if (!wire_lookahead) {
        return;
    }
    p_lua_pushnumber(L, wire_lookahead);
    p_lua_setfield(L, -2, "lookahead");
    if (stats.issued > wire_lookahead) {
        p_lua_pushnumber(L, (double)(stats.issued - 1 - wire_lookahead));
        p_lua_setfield(L, -2, "inputs_tick");
    }
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/gate_lua_inputs/rust_check.h"
#endif
#else
#include "core/gate_lua_inputs/rust.h"
#endif
