/* Field scan: the candidates of a field's fill that are certainly outside the field, skipped in bulk.
 * X4 fills a cell with a field's objects by asking the region's density at each of N random candidates; at a
 * player's arrival at big fields that took seconds, and every player waited. The gate runs X4's random chain
 * ahead over candidates certainly outside every boundary and hands the loop back to X4 at the next one.
 * Turn on: native_gate_field_scan = true ('check': compare only); on in every session; part of region_camera.
 * Limits: any difference from X4's own answers turns the skip off for the session (FIELD_SCAN failures=).
 * History: docs/native/history/field_scan.md */

#ifndef X4MP_RUST_FIELD_SCAN /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * The region camera's stub of the density call in X4's candidate loop calls fsc_density. At a fill's first
 * candidate the gate reads the field's boundaries as capsules and boxes and takes X4's answer as an anchor.
 * From there it steps X4's random chain itself over candidates that are certainly outside every capsule (by
 * draw intervals, or a 64 x 64 grid for many capsules), and writes the loop's frame so that X4 resumes at the
 * next candidate it must ask about. The first candidates of a fill are compared, never skipped. */

/* Entry points (callers in determinism/attention/region_camera.h unless named).
 *   fsc_density(region, point, sp, field)  called by X4 through the stub at 0xee92ff, every candidate
 *   fsc_reset()              rc_arm and the restore
 *   fsc_mode                 set by lua_region_camera (region_camera_lua.h): FSC_SKIP or FSC_CHECK
 *   fsc_status(out, size)    lua_field_scan_status (field_scan/field_scan_lua.h): the FIELD_SCAN status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_field_scan             true (default): skip; 'check': compare only
 *   native_gate_field_scan_test        test only: {slot, ...} run without it
 *   native_gate_field_scan_check_test  test only: {slot, ...} run 'check'
 * No stop reason: a difference turns the skip off for the session (fault=, failures=). */

/* Parts, in determinism/attention/field_scan/, in include order (each needs only the ones above it):
 *   types.h     constants, enums and the per-thread context
 *   state.h     the state, the helpers and the fault
 *   geometry.h  a fill's geometry: capsules, boxes and the groups' spaces
 *   grid.h      the grid of draws a capsule may reach
 *   scan.h      the scan, the hand-back and the density entry
 *   status.h    the FIELD_SCAN status row */

#pragma once

#include "determinism/attention/field_scan/types.h"
#include "determinism/attention/field_scan/state.h"
#include "determinism/attention/field_scan/geometry.h"
#include "determinism/attention/field_scan/grid.h"
#include "determinism/attention/field_scan/scan.h"
#include "determinism/attention/field_scan/status.h"
#else
#include "determinism/attention/field_scan/rust.h"
#endif
