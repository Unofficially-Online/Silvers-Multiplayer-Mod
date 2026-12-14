//! Tempzone order: X4's new temporary zones made by the same request, at the same place, on every PC. X4 lets
//! one new zone wait at a time; the gate parks that slot during the pathing pass and grants the smallest
//! noted request after the join, on the MoveWorker. The region pass's cell zones come from the simulation and
//! a record. On in every session: native_gate_tempzone_order = 'order' and native_gate_tempzone_record. Stop
//! reason 144. In Rust: the state, the zone tests, the rows, the pending table, the record and status (the
//! rest: c_kept_*.h). History: docs/native/history/tempzone_order.md
mod c_api;
mod lua_export;
mod pending_keep;
mod record_keep;
mod rows_write;
mod state;
mod status_write;
mod types;
mod zones_check;

pub use state::STATE;
