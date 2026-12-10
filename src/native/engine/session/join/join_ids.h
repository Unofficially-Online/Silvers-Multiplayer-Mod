/* Join IDs: a joiner's saved objects and MD cues keep the runtime IDs they have on the session.
 * X4's loader gives every loaded object a new ID, and whatever X4 seeds, hashes or orders by ID would part.
 * During the joiner's load a saved object takes its saved slot; anything else takes a private block.
 * Turn on: native_gate_join_ids, native_gate_join_cue_ids: on with joinable slots (join defaults).
 * Limits: needs native_gate_runtime_ids in set mode; the Linux gate does not take part.
 * History: docs/native/history/join_ids.md */

#ifndef X4MP_RUST_JOIN_IDS /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * Before the load the shared ID list grows to the session's next slot, and a private load list is set up.
 * Three patched calls in X4's component import note each node's saved ID. The next ID that a component
 * constructor or the connection maker takes goes into that slot when it is free, else onto the load list.
 * At the admission the list's head jumps over what the load left to the session's next slot, so every
 * later allocation matches the session's. */

/* Entry points (callers in session/join/join.h unless named).
 *   join_ids_arm(next)              join_load, UI thread, before LoadGame: extend the list, patch the import
 *   join_ids_route(shared, caller)  determinism/creation/runtime_ids.h rid_assign: every shared allocation
 *   join_ids_node_hook(...)         called by X4 through thunk slot JOIN_IDS_NODE_THUNK: a component node
 *   join_ids_conn_hook(...)         called by X4 through slot JOIN_IDS_CONN_THUNK: a connection node
 *   join_ids_made_hook(...)         called by X4 through slot JOIN_IDS_MADE_THUNK: get-or-make a connection
 *   join_ids_imported(object, id)   determinism/creation/world_identity.h: a saved object's ID import
 *   join_ids_skip(map, want, why)   join_admit_rid, main thread, at the admission: the head to the session's
 *   join_ids_restore()              join_admit_rid, and core/gate.c at the stop
 *   join_ids_replay(ids, n)         players/slots/pilot_join.h: a rebuilt slot's next n IDs, in order
 *   join_ids_replay_end()           players/slots/pilot_join.h: 1 when exactly those n were placed
 *   join_ids_status(out, size)      the ids= field of JOIN_STATUS */

/* Switches and status (join defaults: tools/dev/native_gate_join_overlays.py; setters in join_lua.h).
 *   native_gate_join_ids       ids_sets: on with joinable slots; refused without runtime IDs set mode
 *   native_gate_join_cue_ids   JOIN_DEFAULT_ON: saved MD cues by the package's CUEI section
 *   A refused arm fails the join with JOIN_WHY_CAPTURE, detail "ids:<stage>".
 *   Status: join_ids_status, the ids= field; the cue_ids= field (session/join/join.h). */

#include "session/join/join_ids/c_shared.h"
static const char *join_ids_stage = "idle"; /* the status's stage */
static volatile LONG64 join_ids_nodes, join_ids_conns, join_ids_noid, join_ids_placed, join_ids_refused,
        join_ids_equal, join_ids_other, join_ids_appended, join_ids_skipped;
#include "session/join/join_ids/c_kept_place.h"
/* ---- Admission ---- */

/* Under the critical section, at the admission: the head to the session's next slot over the run the load
 * left. 0 with why set. */
static int join_ids_skip(unsigned char *map, uint32_t want, const char **why) {
    const rid_counts_t c = rid_counts(map);
    uint32_t at = c.head, n = 0;
    while (at && at != want) {
        const volatile uint64_t *p = rid_slot(map, at);
        if (at > want || n >= c.free || !p || rid_slot_used(map, at)) {
            *why = "ids_run";
            return 0;
        }
        at = (uint32_t)(*p >> 32);
        ++n;
    }
    volatile uint64_t *first = rid_slot(map, want);
    if (at != want || !first || rid_slot_used(map, want) || rid_slot_generation(map, want) ||
        c.free < n + 1u) {
        *why = "ids_target";
        return 0;
    }
    *first &= 0xffffffff00000000ULL;
    *(volatile uint32_t *)(map + RID_F_HEAD) = want;
    *(volatile uint32_t *)(map + RID_F_FREE) = c.free - n;
    join_ids_skipped = n;
    return 1;
}
#include "session/join/join_ids/c_kept_arm.h"

/* ---- Status ---- */

static int join_ids_status(char *out, size_t capacity) {
    const int n =
            snprintf(out, capacity, "%s,%lld/%lld/%lld,%lld/%lld,%lld/%lld,%llu/%u,%lld,%lld", join_ids_stage,
                     (long long)join_ids_nodes, (long long)join_ids_conns, (long long)join_ids_noid,
                     (long long)join_ids_placed, (long long)join_ids_refused, (long long)join_ids_equal,
                     (long long)join_ids_other, (unsigned long long)join_ids_list.allocs, join_ids_list.free,
                     (long long)join_ids_appended, (long long)join_ids_skipped);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "session/join/join_ids/rust_check.h"
#endif
#else
#include "session/join/join_ids/rust.h"
#endif
