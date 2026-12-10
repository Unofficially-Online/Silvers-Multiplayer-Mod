/* Script RNG hooks, part: the two vtable entries swapped here with their handlers, a handler's type and the
 * size of the scope's frame on the hooks' stack. */

/* The Linux gate (linux/gate_script_rng.h) has its own slots, pins and arming, and the entry hooks. */
#ifndef SCRIPT_RNG_OWN_PLATFORM
#define SCRIPT_RNG_CUE_SLOT X4_RVA_CUE_VTABLE_HANDLE_SCRIPT_EVENT_ENTRY /* MD::Cue vtable entry 565 */
/* its handler: a tail jump into MD::Cue_CheckConditions */
#define SCRIPT_RNG_CUE_HANDLER X4_RVA_CUE_HANDLE_SCRIPT_EVENT
/* AICallStackContext vtable entry 565 */
#define SCRIPT_RNG_STACK_SLOT X4_RVA_AI_CALL_STACK_CONTEXT_VTABLE_HANDLE_SCRIPT_EVENT_ENTRY
/* its handler: the call stack's interrupt handler conditions */
#define SCRIPT_RNG_STACK_HANDLER X4_RVA_AI_CALL_STACK_CONTEXT_HANDLE_SCRIPT_EVENT
#endif

typedef uintptr_t (*script_rng_event_fn)(void *, void *, void *, void *);
/* The scope's frame, as the Rust hooks reserve it on their stack. */
#define SCRIPT_RNG_FRAME_BYTES sizeof(script_rng_frame)
