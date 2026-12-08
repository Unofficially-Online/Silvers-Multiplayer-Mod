/* Request entry: X4's velocity request entry, which the pilot inputs own in every session.
 * Every velocity request a ship's Steering step makes enters here, through thunk slot 2528.
 * The dispatch hands it to the pilot inputs when they own the entry, else to the request observer.
 * Turn on: native_gate_pilot_inputs (on in every session) or native_gate_player_request_observer (off).
 * Limits: one owner at a time; the pilot inputs and the observer refuse to install over each other.
 * History: docs/native/history/request.md (shared with the observer) */

/* Entry points.
 *   request_dispatch(...)           called by X4: the velocity request entry, through thunk slot 2528
 *   request_swap(expected, value)   the entry's eight bytes: players/input/pilot_inputs.h and the
 *                                   observer's install and restore (diagnostics/traces/request.h)
 * Shared: REQUEST_RVA, REQUEST_TRAMPOLINE, REQUEST_DISPATCH, request_fn, pilot_entry_owner. */

/* ---- The entry's facts and owner ---- */

#define REQUEST_RVA 0xe5d380u
#define REQUEST_TRAMPOLINE 2496u
#define REQUEST_DISPATCH 2528u
typedef uintptr_t (*request_fn)(void *, double, int, double);
/* The pilot inputs own this entry and thunk slot (on by default); neither side installs over the other. */
static volatile LONG pilot_entry_owner;
static uintptr_t pilot_request(request_fn, void *, double, int, double, uintptr_t);
/* The observer's side of the dispatch, in diagnostics/traces/request/observe.h. */
static uintptr_t request_observe(request_fn original, void *self, double value, int axis, double epsilon,
                                 uintptr_t caller);

/* ---- Dispatch and swap ---- */

/* Every velocity request: to the pilot inputs when they own the entry, else to the observer. */
static uintptr_t request_dispatch(void *self, double value, int axis, double epsilon) {
    uintptr_t caller = X4R((uintptr_t)__builtin_return_address(0));
    if (InterlockedCompareExchange(&pilot_entry_owner, 0, 0)) {
        return pilot_request((request_fn)(thunk + REQUEST_TRAMPOLINE), self, value, axis, epsilon, caller);
    }
    return request_observe((request_fn)(thunk + REQUEST_TRAMPOLINE), self, value, axis, epsilon, caller);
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
