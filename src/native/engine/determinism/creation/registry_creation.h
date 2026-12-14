/* Registry creation: evidence of the fixture's one new ship from its creation to the calls that touch it.
 * The two-player construction test compares that ship's identity and early updates between clients.
 * gate.registry_creation_config sets it up before the first tick; its rows are REGISTRY_CREATION_*.
 * Turn on: native_gate_registry_creation_schema = 1 (D.EXCLUDED, the two-player fixture); off by default.
 * Limits: 4 identity edges, 256 operations; it never writes an actor, a cache, X4 memory, RNG or readiness.
 * History: docs/native/history/registry_creation.md */

/* How it works.
 * At four edges of the ship's creation (the pilot's creation entered and left, the generate left, the
 * setter's second stage left) the selected object is read and checked: the same token, Find gives it twice,
 * its class, owner, macro, controller and agent. Every registry observation of it is kept as an operation,
 * paired with the AI scope it happened in. A diagnostic identity is never operational readiness. */

/* Entry points (callers in core/gate.c unless named; lua_* in registry_creation/registry_creation_lua.h).
 *   registry_creation_configure(...)      lua_registry_creation_config, UI thread, before the first tick
 *   registry_creation_rng_preimage, registry_creation_attachment_snapshot
 *                                         determinism/random/creation_rng.h, its configuration
 *   registry_creation_trace(index, edge)  the creation trace (diagnostics/traces), the creating thread
 *   registry_creation_observe(...)        registry_record_update (registry_native.h), any thread
 *   registry_creation_origin_enter, _origin_end   registry_origin.h enter, leave and abort
 *   registry_creation_stop()              the first step of the stop
 *   registry_creation_status, _identity_format, _operation_format   the REGISTRY_CREATION_* rows, UI thread
 * Switch: native_gate_registry_creation_schema = 1 (excluded from sessions: the two-player fixture). */

/* Parts, in determinism/creation/registry_creation/, in include order (each needs only the ones above it):
 *   configure.h   configuration, and the creation RNG's view of it
 *   identity.h    the four identity edges of the selected ship
 *   operations.h  every registry observation of it, paired with its AI scope
 *   rows.h        the REGISTRY_CREATION_* rows */

/* ---- Records and state ---- */

typedef struct {
    uint64_t sequence, md_anchor, creation, creation_enter, creation_leave, tick, handle;
    uint64_t object, runtime, owner, macro, lookup_first, lookup_second, controller, agent, slots, map_before,
            map_after;
    uint64_t pending_order;
    unsigned pending_kind;
    unsigned edge, thread, error, lookup, admitted, relationship, open_scopes, creation_error, complete,
            closed;
    registry_origin_identity presence;
} registry_creation_identity_record;
typedef struct {
    uint64_t enter, leave, md_enter, md_leave, tick, handle, object, runtime, owner, caller, verified;
    uint64_t context, exec, program, begin, end, result, script_hash, creation;
    unsigned kind, source, thread, error, paired, closed, normal, unwound, stop_overlap, mode, classification;
    unsigned identity_at_entry, captured;
    char script[96];
} registry_creation_operation;
static SRWLOCK registry_creation_lock = SRWLOCK_INIT;
static volatile LONG registry_creation_configured;
static unsigned registry_creation_closing, registry_creation_identity_count,
        registry_creation_operation_count;
static uint64_t registry_creation_sequence, registry_creation_failures, registry_creation_dropped;
static unsigned registry_creation_open, registry_creation_peak, registry_creation_stop_open;
static unsigned registry_creation_identity_open, registry_creation_identity_stop_open;
static unsigned registry_creation_unpaired, registry_creation_workers, registry_creation_kinds,
        registry_creation_identity_admitted;
static uint64_t registry_creation_handle, registry_creation_runtime, registry_creation_object,
        registry_creation_owner;
static uint64_t registry_creation_tick;
static unsigned registry_creation_thread;
static char registry_creation_digest[65], registry_creation_rng_manifest[CREATION_RNG_MANIFEST_CAP];
static unsigned registry_creation_ack_mode, registry_creation_acks, registry_creation_ack_phase;
static registry_creation_identity_record registry_creation_identities[REGISTRY_CREATION_IDENTITIES];
static registry_creation_operation registry_creation_operations[REGISTRY_CREATION_OPERATIONS];

/* The registry MD order at this moment, to place a record among the MD events. */
static uint64_t registry_creation_anchor(void) {
    return (uint64_t)InterlockedCompareExchange64(&registry_md_order, 0, 0);
}
static void registry_creation_error_locked(unsigned error) {
    if (error) {
        ++registry_creation_failures;
        registry_creation_identity_admitted = 0;
    }
}

#include "determinism/creation/registry_creation/configure.h"
#include "determinism/creation/registry_creation/identity.h"
#include "determinism/creation/registry_creation/operations.h"
#include "determinism/creation/registry_creation/rows.h"
