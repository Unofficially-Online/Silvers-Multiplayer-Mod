/* Request entry, part: the entry's facts and X4's function type (C in both builds: thunk_emit.h's recipe and
 * pilot_inputs read them). */

#define REQUEST_RVA 0xe5d380u
#define REQUEST_TRAMPOLINE 2496u
#define REQUEST_DISPATCH 2528u
typedef uintptr_t (*request_fn)(void *, double, int, double);
