/* World wait, types: the hooked entry, its caller and vtable, the hooked function's type, the guard record of
 * one Wait restore and a pin's row, shared by the C module, its Rust shell, ai_wait_rng and the tests
 * (determinism/scripts/world_wait.h). */

#ifndef LOCKSTEP_WORLD_WAIT_TYPES_H
#define LOCKSTEP_WORLD_WAIT_TYPES_H
#include <stdint.h>

#define WORLD_WAIT_ENTRY X4_RVA_WAIT_ACTION_REATTACH /* WaitAction's Reattach: the restore of a saved Wait */
#define WORLD_WAIT_CALLER X4_AI_DIRECTOR_IMPORT_REATTACH_RETURN /* the importer's call of it */
#define WORLD_WAIT_VTABLE X4_RVA_WAIT_ACTION_VTABLE /* WaitAction's vtable */
typedef unsigned char (*world_wait_fn)(void *, void *, void *);
typedef struct {
    uintptr_t self, exec, value, context, context_vtable, entity, script, program, begin, end, vtable;
    uint64_t lifetime, runtime, saved, pc, slot, time;
    unsigned version, since, tag;
    unsigned char blocking;
    uintptr_t listeners;
    unsigned char timeout[16], expression[X4_WAIT_ACTION_DURATION_EXPRESSION_SIZE];
    char name[96];
} world_wait_guard;

/* A pinned range of X4's code: rva, size, SHA-256 of the 9.00 bytes (world_wait_pins.h's list). */
typedef struct {
    unsigned rva, size;
    const char *sha;
} world_wait_pin;
#endif
