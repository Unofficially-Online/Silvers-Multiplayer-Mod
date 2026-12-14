/* Input times, Lua surface: gate.input_times_status() (players/input/input_times.h), the INPUT_TIMES row
 * with the fresh cursor's part.
 * Turn on: always with native_gate_pilot_stock.
 * History: docs/native/history/input_times.md */

#ifndef X4MP_RUST_INPUT_TIMES /* the C Lua methods; Rust: rust_lua.h */
/* ---- Status ---- */

/* gate.input_times_status(): where an own input's time went since the last call (input_times.h). */
static int lua_input_times_status(lua_State *L) {
    char out[640];
    out[0] = 0;
    int n = itime_status(out, sizeof(out), pilot_delay);
    if (n > 0) {
        const int more = pfresh_status(out + n, sizeof(out) - (size_t)n);
        n += more;
    }
    n = srow_done("input_times_status", out, sizeof(out), n);
    if (n > 0) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/input_times/rust_check.h"
#endif
#else
#include "players/input/input_times/rust_lua.h"
#endif
