/* Motion watch: each watched ship's pathing state, flight model and inputs, one row a step (diagnostic).
 * Two clients' rows compare field by field, so the first tick and field that part name the input that
 * rounds differently. Option rows trace who wrote it: orders, targets, events, refreshes, doors, routes.
 * Turn on: native_gate_motion_watch = {saved IDs}, off by default; the other motion_watch switches add rows.
 * Limits: Windows gate, at most 96 ships. Rows carry portable keys, never pointers or runtime IDs.
 * History: docs/native/history/motion_watch.md */

/* How it works. Each admitted step in slot 6, after the pathing join, the watch reads each ship's controller,
 * both pathing state slots, the agent's flight model and its path into a row; a digest row hashes the same
 * fields by group. The option rows send X4's calls (order queueing, parameter refreshes, door tests) through
 * stubs on a page of our own, or swap vtable entries (SetTarget, event dispatch, door listeners) for
 * forwarders. Each records a watched ship's call and runs X4's code unchanged. Zone members join the list at
 * each world capture. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/watches/motion_watch/motion_watch_lua.h.
 *   motion_watch_add(saved)          lua_motion_watch: the probe, before the first admitted step
 *   motion_watch_zone_add(saved)     lua_motion_watch_zone: ships of that zone join at each world capture
 *   motion_watch_zone_xs()           lua_motion_watch_zone_xs: the zone's XS ships instead
 *   motion_watch_frame(tick)         lua_motion_watch_frame: slot 6 of every admitted step, the rows
 *   motion_order_arm()               lua_motion_watch_orders: order, refresh, target and event hooks
 *   motion_door_arm()                lua_motion_watch_doors: the dock door hooks
 *   motion_spline_arm()              lua_motion_watch_splines: spline request rows
 *   motion_spline_begin, _seen, _end determinism/flight/spline.h, each spline update (spline_diag is on)
 *   motion_zone_note(...)            session/world_hash.h, each item of a world capture (zones armed)
 *   motion_order_owned(), motion_order_restore()   the ownership list and finish()
 *   motion_watch_row, _digest, motion_order_row, ... the Lua row functions; motion_watch_status the status
 *   motion_watch_lookup, motion_watch_rva, motion_watch_hex, motion_chain, motion_watch_saved
 *                                    used by the bank and wreck watches, body_pose, path_transforms and
 *                                    island_order: the first four stand first in this file, in a section */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua). All diagnostic, all off.
 *   native_gate_motion_watch               {saved IDs}: the watched ships, MOTION_WATCH rows
 *   native_gate_motion_watch_digest        true: a MOTION_DIGEST row per ship and step
 *   native_gate_motion_watch_orders        true: MOTION_ORDER, _TARGET, _EVENT, _REFRESH rows
 *   native_gate_motion_watch_doors         true: MOTION_DOOR rows
 *   native_gate_motion_watch_splines       true: MOTION_SPLINE rows; needs the spline hook
 *   native_gate_motion_watch_spline_every  true: a spline row on every watched update
 *   native_gate_motion_watch_zones         {zone saved IDs}: zone members join; needs the world captures
 *   native_gate_motion_watch_zones_xs      true: the zones' XS ships instead of S to XL
 *   Stop reason: none of its own. A hook that is no longer ours fails the gate's ownership check (core 3).
 *   Status: motion_watch_status (gate.motion_watch_status); census_cadence.py parses the rows. */

/* Parts, in include order (each needs only the ones above it):
 *   diagnostics/watches/motion_watch/list.h        the row, the watched ships, their portable references
 *   diagnostics/watches/motion_watch/zones.h       zone members, joined at each world capture
 *   diagnostics/watches/motion_watch/models.h      the flight models' fields: Steering and Spline
 *   diagnostics/watches/motion_watch/read.h        one ship's row read each step, and the frame
 *   diagnostics/watches/motion_watch/rows.h        the MOTION_WATCH and MOTION_DIGEST row text
 *   diagnostics/watches/motion_watch/orders.h      order, refresh, target and event rows, their arming
 *   diagnostics/watches/motion_watch/doors.h       dock door rows
 *   diagnostics/watches/motion_watch/splines.h     spline request rows
 *   diagnostics/watches/motion_watch/ownership.h   the hooks' ownership and restore, order and target rows
 *   diagnostics/watches/motion_watch/status.h      the status line */

/* ---- Shared helpers (the bank and wreck watches and other modules use them too) ---- */

/* A vtable's or code address's RVA in X4's image (canonical vtables), all ones outside it. */
static uint32_t motion_watch_rva(const void *p) {
    const unsigned char *q = (const unsigned char *)pslot_canonical_vtable((uintptr_t)p);
    return q >= image && q < X4P(0x6fa9000) ? (uint32_t)(X4R(q)) : 0xffffffffu;
}
/* The component of a runtime ID: X4's own lookup through the runtime-ID map; tests set their own. */
typedef void *(*motion_watch_find_fn)(void *, uint64_t, unsigned);
typedef void *(*motion_watch_lookup_fn)(uint64_t);
static void *motion_watch_engine_lookup(uint64_t runtime) {
    void *map = NULL;
    if (!read_local(X4P(0x6cf1500), &map, 8) || !map) {
        return NULL;
    }
    return ((motion_watch_find_fn)(void *)(X4P(0xced70)))(map, runtime, 4);
}
static motion_watch_lookup_fn motion_watch_lookup = motion_watch_engine_lookup;
/* Bytes as lowercase hex into out (2 * n + 1 chars). */
static void motion_watch_hex(char *out, const unsigned char *bytes, unsigned n) {
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < n; i++) {
        out[2 * i] = digits[bytes[i] >> 4];
        out[2 * i + 1] = digits[bytes[i] & 15];
    }
    out[2 * n] = 0;
}
/* The first `want` image return addresses from `skip` frames up (our own frames are not in the image). */
static void motion_chain(unsigned skip, uint32_t *chain, unsigned want) {
    for (unsigned k = 0; k < want; k++) {
        chain[k] = 0xffffffffu;
    }
    void *frames[16];
    USHORT n = unwind_capture(skip, 16, frames, NULL);
    unsigned k = 0;
    for (USHORT j = 0; j < n && k < want; j++) {
        uint32_t rva = motion_watch_rva(frames[j]);
        if (rva != 0xffffffffu) {
            chain[k++] = rva;
        }
    }
}

#include "diagnostics/watches/motion_watch/list.h"
#include "diagnostics/watches/motion_watch/zones.h"
#include "diagnostics/watches/motion_watch/models.h"
#include "diagnostics/watches/motion_watch/read.h"
#include "diagnostics/watches/motion_watch/rows.h"
#include "diagnostics/watches/motion_watch/orders.h"
#include "diagnostics/watches/motion_watch/doors.h"
#include "diagnostics/watches/motion_watch/splines.h"
#include "diagnostics/watches/motion_watch/ownership.h"
#include "diagnostics/watches/motion_watch/status.h"
