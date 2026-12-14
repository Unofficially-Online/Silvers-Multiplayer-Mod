/* Radar events, types: the swapped vtable entry, X4's handler, the row limit, the handler's type and the row,
 * shared by the C module, its Rust shell and the tests (determinism/scripts/radar/radar.h). */

#ifndef LOCKSTEP_RADAR_TYPES_H
#define LOCKSTEP_RADAR_TYPES_H
#include <stdint.h>

#define RADAR_ENTRY 0x2c6a970u
#define RADAR_HANDLER 0xcb3da0u
#define RADAR_EVENT_LIMIT 4096u
typedef void (*radar_fn)(void *, void *, unsigned);
typedef struct {
    uint64_t tick, ordinal;
    unsigned actor, source, flags;
    char script[96];
} radar_event;
#endif
