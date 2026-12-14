/* Nav octrees, part. The C module and the Rust shell share the same tables, locks and callbacks. */

#ifndef LOCKSTEP_NAV_OCTREE_TYPES_H
#define LOCKSTEP_NAV_OCTREE_TYPES_H

#include "determinism/navigation/nav_octree/facts.h"
#include "determinism/navigation/nav_octree/state.h"

/* Saver and joiner share these transfer records. */
typedef struct {
    uint64_t index, id, assigned;
    uint8_t flag, agreed, shown, live;
} noct_join_entry;
typedef struct {
    uint64_t id, due;
    uint8_t flag;
} noct_join_hide;

#endif
