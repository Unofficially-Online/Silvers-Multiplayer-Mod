//! Spline flight: X4's spline flight model update, made to consume each route on the same tick on every PC. A
//! route is computed on X4's calculator thread, and an update used it as soon as it was published, which
//! depended on each PC's speed. The model's vtable entry leads to our hook: before a fixture ship's update
//! the hook waits (bounded) until the model's front request is published, and with the join for all every
//! update of an admitted frame waits; under the spline phase (spline_phase) the calculator publishes at fixed
//! points and none waits. On in every session: native_gate_spline_diag, _refresh (fresh obstacle geometry),
//! _join, _join_all. Stop 57: the install failed; 58: a read or a wait failed. Kept C: scw_phase_on
//! (spline_phase's flag; c_shared.h). History: docs/native/history/spline.md. C twin:
//! determinism/flight/spline.h.

mod c_api;

mod census_read;
mod hook_install;
mod lua_export;
mod requests_read;
mod route_join;
mod state;
mod types;
mod update_wrap;
