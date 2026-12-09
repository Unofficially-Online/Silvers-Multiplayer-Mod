/* Interrupt faults, Lua functions: gate.interrupt_faults() reads the INTERRUPT_FAULTS row and
 * interrupt_fault_row(index) one fault of the ring.
 * Module: determinism/scripts/interrupt_faults.h. */

#ifndef X4MP_RUST_INTERRUPT_FAULTS /* the C Lua methods; Rust: rust_lua.h */
static int lua_interrupt_faults(lua_State *L) {
    char out[1024];
    int n = accept_ui() ? ifault_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_interrupt_fault_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < IFAULT_RING && floor(index) == index) {
        n = ifault_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/interrupt_faults/rust_check.h"
#endif
#else
#include "determinism/scripts/interrupt_faults/rust_lua.h"
#endif
