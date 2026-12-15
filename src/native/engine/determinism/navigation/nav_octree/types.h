#include "diagnostics/mem_count/session.h"
/* Nav octrees, part. The C module and the Rust shell share the same tables, locks and callbacks. */

#ifndef LOCKSTEP_NAV_OCTREE_TYPES_H
#define LOCKSTEP_NAV_OCTREE_TYPES_H

/* The C tests read each redirect in installation order. */
#ifndef X4MP_RUST_NAV_OCTREE /* Rust: the shell defines these records from the Rust layouts */
/* Rust bridge builds: the generated layout checks read the records' padding by its Rust name, so the C records name
 * it there (here and in state.h) and the redirect table gives it its zero (NOCT_PADS_ZERO); the C-only build keeps
 * C's implicit padding: the same text and code as before. */
#ifdef X4_RUST_BRIDGE
#define NOCT_PADS_ZERO , {0}
#else
#define NOCT_PADS_ZERO
#endif
typedef struct {
    unsigned rva, target;
    unsigned char op, kind;
#ifdef X4_RUST_BRIDGE
    unsigned char pad[2];
#endif
} noct_site;
#endif

#include "determinism/navigation/nav_octree/facts.h"
#include "determinism/navigation/nav_octree/state.h"

/* Saver and joiner share these transfer records (session/join builds them by field name). */
#ifndef X4MP_RUST_NAV_OCTREE /* Rust: the shell defines them from the Rust layouts (with their named pads) */
typedef struct {
    uint64_t index, id, assigned;
    uint8_t flag, agreed, shown, live, pad[4]; /* zero-filled tail */
} noct_join_entry;
typedef struct {
    uint64_t id, due;
    uint8_t flag, pad[7]; /* zero-filled tail */
} noct_join_hide;
#endif

#endif
