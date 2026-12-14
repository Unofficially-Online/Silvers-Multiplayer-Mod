/* Interrupt step, types: the step function's entry, the row limit, X4's step function type and the
 * INTERRUPT_STEP row, shared by the C module, its Rust shell and the parts that read a row
 * (determinism/scripts/interrupt_step.h). */

#ifndef LOCKSTEP_INTERRUPT_STEP_TYPES_H
#define LOCKSTEP_INTERRUPT_STEP_TYPES_H
#include <stdint.h>

#define INTERRUPT_STEP_ENTRY X4_RVA_EXEC_STATE_STEP
#define INTERRUPT_STEP_LIMIT 8192u
typedef void (*interrupt_step_fn)(void *);
typedef struct {
    uint64_t tick, ordinal, parent, pc, next, type, action, rng_before, rng_after;
    uint64_t trigger_visit, trigger_children;
    unsigned actor, chance, flags_before, flags_after;
} interrupt_step_sample;
#endif
