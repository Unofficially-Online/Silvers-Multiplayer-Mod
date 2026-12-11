/* Interrupt, types: the hooked entries, the row limit, X4's two function types and the INTERRUPT row,
 * shared by the C module, its Rust shell and the parts that read a row (determinism/scripts/interrupt.h). */

#ifndef LOCKSTEP_INTERRUPT_TYPES_H
#define LOCKSTEP_INTERRUPT_TYPES_H
#include <stdint.h>

#define INTERRUPT_ENTRY X4_RVA_EXEC_STATE_RUN_RANGE
#define INTERRUPT_EVENT_ENTRY X4_RVA_AI_SCRIPT_CONTEXT_VTABLE_HANDLE_SCRIPT_EVENT_ENTRY
#define INTERRUPT_EVENT_HANDLER X4_RVA_AI_SCRIPT_CONTEXT_HANDLE_SCRIPT_EVENT
#define INTERRUPT_LIMIT 8192u
typedef uintptr_t (*interrupt_fn)(void *, void *, uint64_t, uint64_t, unsigned char);
typedef void (*interrupt_event_fn)(void *);
typedef struct {
    uint64_t tick, ordinal, begin, end, pc, rng_before, rng_after, values[2], result;
    unsigned actor, kind, event, flags_before, flags_after, types[2], mode;
    uint64_t trigger_cause, trigger_occurrence, trigger_steps;
    unsigned trigger_status;
    char script[96];
} interrupt_sample;
#endif
