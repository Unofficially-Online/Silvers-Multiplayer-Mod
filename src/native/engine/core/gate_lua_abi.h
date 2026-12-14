/* Gate Lua ABI: the Lua 5.1 C functions the gate calls, resolved from X4's own Lua runtime.
 * X4 removes ffi.load, so the gate is a Lua 5.1 module, like the fixed-tick DLL before it.
 * Also holds gate.relay_host: the opt-in remote relay address, set before the gate starts.
 * Shared by the Windows and the Linux gate.
 * History: docs/native/history/gate_lua_abi.md */

#ifndef X4MP_RUST_GATE_LUA_ABI /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   p_lua_*          every Lua method; filled once by luaopen_x4lan_gate (core/gate.c), by export name
 *   lua_relay_host   gate.relay_host("a.b.c.d"): the probe, before gate.start (later: the same one only) */

#include "core/gate_lua_abi/c_shared.h"

/* ---- Relay address ---- */

/* Once started, only the same address returns 1: the probe repeats its configuration after a UI reload. */
static int lua_relay_host(lua_State *L) {
    uint32_t address;
    int ok = relay_host_parse(p_lua_tolstring(L, 1, NULL), &address);
    if (ok && used) {
        ok = address == relay_address;
    } else if (ok) {
        relay_address = address;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/gate_lua_abi/rust_check.h"
#endif
#else
#include "core/gate_lua_abi/rust.h"
#endif
