/* Memory count: the process's memory and the part the gate's own code holds, as one status row.
 * A long session's X4 grows, and this row tells how much of that is the mod's own allocations.
 * Every malloc, calloc, realloc, free, VirtualAlloc and VirtualFree in the gate goes through a counter.
 * Always on: the wrappers are compiled in. The probe logs a MEMORY row every native_gate_memory_rows ticks
 * (absent: 1800, one game minute; false: none), and the session info box shows the private bytes.
 * Limits: VirtualAlloc bytes are what the gate asked for, an upper bound; X4's own memory is not split up.
 * History: docs/native/history/mem_count.md */

#ifndef X4MP_RUST_MEM_COUNT /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 * The gate.* methods are in diagnostics/lua/mem_count_lua.h.
 *   malloc, calloc, realloc, free       every module of the gate: the macros at the end of this file
 *   VirtualAlloc, VirtualFree           every module of the gate: the same calls, counted
 *   memory_status(out, capacity)        lua_memory_status: gate.memory_status()
 * Include it first in core/gate.c, after the system headers: the macros must be seen by every module. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_memory_rows   the probe's MEMORY row every N ticks; absent 1800, false none (measurement)
 *   Status: memory_status, one row; tools/dev/memgrow.py and the session info box read its keys. */

#ifndef LOCKSTEP_MEM_COUNT_H
#define LOCKSTEP_MEM_COUNT_H
#include "diagnostics/mem_count/c_shared.h" /* the counters, the wrappers, the macros: both builds */

/* ---- Status row ---- */

typedef BOOL(WINAPI *memc_counters_fn)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
/* The process's figures (" process=unread" when the system call fails) and the gate's counters. */
static int memory_status(char *out, size_t capacity) {
    static memc_counters_fn counters;
    if (!counters) {
        counters = (memc_counters_fn)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                    "K32GetProcessMemoryInfo");
    }
    PROCESS_MEMORY_COUNTERS_EX m;
    memset(&m, 0, sizeof(m));
    m.cb = sizeof(m);
    const int got = counters && counters(GetCurrentProcess(), (PPROCESS_MEMORY_COUNTERS)&m, sizeof(m));
    status_row row = status_begin(out, capacity);
    status_u64(&row, "private", got ? m.PrivateUsage : 0);
    status_u64(&row, "ws", got ? m.WorkingSetSize : 0);
    status_u64(&row, "peak_ws", got ? m.PeakWorkingSetSize : 0);
    status_i64(&row, "heap", memc_heap_live);
    status_i64(&row, "heap_n", memc_heap_blocks);
    status_i64(&row, "heap_in", memc_heap_in);
    status_i64(&row, "heap_out", memc_heap_out);
    status_i64(&row, "virtual", memc_virtual_live);
    status_key(&row, "virtual_n");
    status_append_i64(&row, memc_virtual_regions);
    status_append_text(&row, got ? "" : " process=unread");
    return status_end(&row);
}
#endif
#else
#include "diagnostics/mem_count/rust.h"
#endif
