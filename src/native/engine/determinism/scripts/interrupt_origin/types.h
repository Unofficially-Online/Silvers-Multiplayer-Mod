/* Interrupt origin, types: a known call site and what a caller address resolved to, shared by the C module
 * and its Rust shell (determinism/scripts/interrupt_origin.h). Only stdint types: includable alone. */

#ifndef LOCKSTEP_INTERRUPT_ORIGIN_TYPES_H
#define LOCKSTEP_INTERRUPT_ORIGIN_TYPES_H
#include <stdint.h>

typedef struct {
    uint32_t caller;
    unsigned char call[5];
} interrupt_callsite;
typedef struct {
    uint64_t raw, caller;
    unsigned source;
} interrupt_origin;

#endif
