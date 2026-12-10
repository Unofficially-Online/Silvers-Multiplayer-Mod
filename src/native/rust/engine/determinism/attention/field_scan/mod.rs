//! Field scan: the candidates of a field's fill that are certainly outside the field, skipped in bulk. X4 fills a
//! cell by asking the region's density at each of N random candidates; the gate runs X4's random chain ahead over
//! candidates certainly outside every boundary and hands the loop back to X4 at the next one it must ask.
//! Turn on: native_gate_field_scan = true ('check': compare only); part of the region camera (its stub calls in).
//! Any difference from X4's own answers turns the skip off for the session (FIELD_SCAN failures=).
//! History: docs/native/history/field_scan.md
mod c_api;
mod candidates_find;
mod candidates_verify;
mod contexts_find;
mod density_filter;
mod fault_latch;
mod geometry_compute;
mod grid_compute;
mod lua_export;
mod module_arm;
mod shapes_read;
mod state;
mod status_write;
mod types;
