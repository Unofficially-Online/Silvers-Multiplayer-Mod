/* Solver init, part: the numbers, the modes and the 'measure' row that the tests and core/gate.c use (outside
 * the Rust switch), and the sites' table (solver_init_sites.h), which stays C. */

#include "determinism/flight/solver_init_sites.h"

/* ---- X4 facts ---- */

#define SINIT_SOLVER 0xd47ac0u
#define SINIT_SOLVER_BYTES X4_MOTION_SOLVER_SIZE
#define SINIT_ALLOCATOR X4_RVA_MEMORY_ALLOCATE

/* ---- Modes and numbers ---- */

#define SINIT_STOP_REASON 254u
#define SINIT_CATS 8u
#define SINIT_CHECK_PER_TICK 16u
#ifndef SINIT_OWNED_DUE
#define SINIT_OWNED_DUE 1 /* the gate: its check turns (core/gate.c check_turn); all 2,299 sites are read */
#endif
#define SINIT_MEASURE_FILL 0xa5u
#define SINIT_MEASURE_ROWS 2048u
#define SINIT_MEASURE_PER_SITE 4u
#define SINIT_PAGE_BYTES ((0x200u + SINIT_SITES * 16u + 0xfffu) & ~0xfffu)
/* page offsets: the constructor stub at 0, the allocation stub, its unwind data, the thunks */
#define SINIT_ALLOC_STUB 0x100u
#define SINIT_UNWIND 0x180u
#define SINIT_THUNKS 0x200u
#define SINIT_THUNK_BYTES 16u
enum {
    SINIT_OFF,
    SINIT_ZERO,
    SINIT_MEASURE,
    SINIT_CROSS,
    SINIT_VERIFY
};
/* gate.solver_init with no arguments (the release line's form): only the motion solvers are patched. */
#define SINIT_SOLVERS_ONLY_SKIP (0xffu & ~(1u << 6))

/* ---- 'measure' rows ---- */

typedef struct {
    uint64_t tick;
    uint32_t site, size, unset, ranges;
    uint32_t range_at[8], range_len[8];
} sinit_row_t;
