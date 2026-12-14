/* Request entry: X4's velocity request entry, which the pilot inputs own in every session.
 * Every velocity request a ship's Steering step makes enters here, through thunk slot 2528.
 * The dispatch hands it to the pilot inputs when they own the entry, else to X4's own entry.
 * Turn on: native_gate_pilot_inputs (on in every session).
 * History: docs/native/history/request.md (shared with the observer) */

#ifndef X4MP_RUST_REQUEST_ENTRY /* the C module; Rust: src/native/rust/engine */
/* Entry points.
 *   request_dispatch(...)           called by X4: the velocity request entry, through thunk slot 2528
 *   request_swap(expected, value)   the entry's eight bytes: players/input/pilot_inputs.h
 * Shared: REQUEST_RVA, REQUEST_TRAMPOLINE, REQUEST_DISPATCH, request_fn, pilot_entry_owner. */

/* Parts: request_entry/types.h (the entry's facts, X4's function type), request_entry/c_shared.h (the owner
 * flag, the pilot inputs' entry); both C in both builds. */
#include "players/input/request_entry/types.h"
#include "players/input/request_entry/c_shared.h"

/* ---- Dispatch and swap ---- */

/* Every velocity request: to the pilot inputs when they own the entry, else to X4's own entry. */
static uintptr_t request_dispatch(void *self, double value, int axis, double epsilon) {
    uintptr_t caller = X4R((uintptr_t)__builtin_return_address(0));
    if (InterlockedCompareExchange(&pilot_entry_owner, 0, 0)) {
        return pilot_request((request_fn)(thunk + REQUEST_TRAMPOLINE), self, value, axis, epsilon, caller);
    }
    return ((request_fn)(thunk + REQUEST_TRAMPOLINE))(self, value, axis, epsilon);
}
/* The entry's first eight bytes by compare-and-swap; the pilot inputs install with it too. */
static int request_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(REQUEST_RVA), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t found = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(REQUEST_RVA)),
                                                            (LONG64)value, (LONG64)expected);
    VirtualProtect(X4P(REQUEST_RVA), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(REQUEST_RVA), 8);
    return found == expected;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/request_entry/rust_check.h"
#endif
#else
#include "players/input/request_entry/rust.h"
#endif
