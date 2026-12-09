/* World census: a hash of every saved and created object's state, the same on every client.
 * Each client's report carries it, so a split in the simulated world stops the session at the relay.
 * Each capture reads about 550,000 objects into four roots: topology, health, motion and timing.
 * Turn on: native_gate_world_hash_stride = 1800, schema 'WORLD_IMPORTED_2', spread 900, record 8 (all on).
 * Limits: read-only; what it cannot read is counted and flagged (class, motion, reference), never hashed raw.
 * History: docs/native/history/world_hash.md */

#ifndef X4MP_RUST_WORLD_HASH /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The table holds one row per saved ID, sorted, then the created objects' rows (key bit 63).
 * A row's four domain hashes come from the object's fields; its key and hashes feed the four roots.
 * The spread census reads the rows in parts over the ticks before each publish tick, alike on every client.
 * After each published capture the rows that changed go to a record file beside the log, on a writer thread.
 * Dead objects, temp zones without a parent and the camera anchor's subtree read as absent. */

/* Entry points (callers in core/gate.c unless named; all on the UI thread at a step boundary).
 * The gate.* methods are in session/world_hash/world_hash_lua.h.
 *   world_hash_capture(tick, schema)       gate.world_capture / world_capture_nav_v2: a full capture (tick 1)
 *   world_spread_step(tick, first, ...)    gate.world_capture_spread: one part of a spread cycle per tick
 *   world_record_arm(prefix, keep)         gate.world_record: at the probe's load
 *   world_record_write(tick)               gate.world_record_write: after each published capture
 *   world_record_full_next                 session/join/join.h: the next record is whole (a join's T+1)
 *   world_hash_watch_add(text, length)     gate.world_watch: a watched saved key, before the first capture
 *   world_nav_hash(tick, out, size)        gate.world_nav_hash: the navigation parts between captures
 *   world_health_row, world_controller_row
 *                                          gate.world_health / gate.world_controller: watch i's rows now
 *   world_static_add(tick)                 gate.world_static: WORLD_STATIC rows at that capture
 *   world_spread_status, world_record_status, world_nav_status   the status rows
 *   world_hash_item_at, world_hash_changed session/join/join.h and join_world.h read the last capture's rows
 *   world_hash_member_note, world_hash_after_item   observers: diagnostics/watches/motion_watch.h and
 *                                          determinism/attention/hybrid.h */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua; the probe's world hash block).
 *   native_gate_world_hash_stride       1800 (on): ticks between published captures
 *   native_gate_world_hash_schema       'WORLD_IMPORTED_2' (on): with navigation fields; unset is schema 1
 *   native_gate_world_hash_spread       900 (on): the capture read in parts over the ticks before publish
 *   native_gate_world_record            8 (on): record files kept, 1..16
 *   native_gate_world_hash_shields      'canonical' (on): shields in canonical form
 *   native_gate_world_hash_join         on with joinable slots (build_play_overlay.py): a capture at T+1
 *   native_gate_world_hash_watch        play sessions' watch list (tools/build_play_overlay.py)
 *   native_gate_world_nav_stride        diagnostic, soak profile 30: navigation parts between captures
 *   native_gate_world_health_ticks      diagnostic: WORLD_HEALTH rows of the watches
 *   native_gate_world_controller_rows   diagnostic: WORLD_CONTROLLER rows of the watches
 *   native_gate_world_static            diagnostic: WORLD_STATIC rows at up to eight capture ticks
 * A failed capture is counted (failures) and stops further captures; it is no stop reason of its own. */

/* Parts, in include order (each needs only the ones above it); folder session/world_hash/. The "kept" parts
 * stay C when the module is switched to Rust (session/world_hash/c_kept.h includes them, in this order).
 *   types.h               the types and constants tests and neighbours use; first session/world_nav.h (the
 *                         navigation controller's fields, own module)
 *   tables.h     (kept)   the item tables, the SHA-256 handles, the reader, the neighbours' calls
 *   items.h               the census state, the navigation pins, the watches, the hash helpers
 *   reads.h               one object's class bitmap, references, vectors and motion
 *   static.h     (kept)   WORLD_STATIC rows (diagnostic)
 *   row.h                 what reads as absent, and one object's row
 *   table.h      (kept)   the table: saved rows, a joiner's gone rows, created rows
 *   nav_index.h  (kept)   the navigation index buffers, the item lookup
 *   capture.h             the finds, open, full and spread captures; the dead and camera anchor finds
 *   roots.h      (kept)   a capture's rows into the four roots, the roots' end
 *   record.h     (kept)   the census record files and their writer thread
 *   nav.h        (kept)   the nav-only hash between captures
 *   nav_rows.h            the nav-only hash's text and status
 *   rows.h                WORLD_HEALTH and WORLD_CONTROLLER rows (diagnostic) */

#include <stdlib.h>
#include "session/world_hash/types.h"
#include "session/world_hash/tables.h"
#include "session/world_hash/items.h"
#include "session/world_hash/reads.h"
#include "session/world_hash/static.h"
#include "session/world_hash/row.h"
#include "session/world_hash/table.h"
#include "session/world_hash/nav_index.h"
#include "session/world_hash/capture.h"
#include "session/world_hash/roots.h"
#include "session/world_hash/record.h"
#include "session/world_hash/nav.h"
#include "session/world_hash/nav_rows.h"
#include "session/world_hash/rows.h"
#else
#include "session/world_hash/rust.h"
#endif
