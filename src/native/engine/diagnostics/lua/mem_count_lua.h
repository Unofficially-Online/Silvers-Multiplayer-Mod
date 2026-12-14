/* Memory count, Lua surface: gate.memory_status() is the MEMORY row, the process's and the gate's own memory.
 * Always on: the probe logs it every native_gate_memory_rows ticks.
 * Module: diagnostics/mem_count.h. History: docs/native/history/mem_count.md */

#ifndef X4MP_RUST_MEM_COUNT /* the C Lua methods; Rust: rust_lua.h */
/* ---- Status ---- */

static int lua_memory_status(lua_State *L) {
    char out[320];
    const int n = memory_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/mem_count/rust_check.h"
#endif
#else
#include "diagnostics/mem_count/rust_lua.h"
#endif
