//! Pilot fresh: the steering cursor read once more right before the tick's input report is sealed.
//! X4 reads the mouse early in a step but the cursor keeps moving until the report leaves; at the gate's tick
//! X4's own cursor read runs once more, its three outputs replace the record's and X4's bytes are put back.
//! Turn on: `native_gate_pilot_fresh = true` (on unless false). A fault turns it off.
//! Limits: only cursor steering, only with this client's controls active and in front.
//! History: docs/native/history/pilot_fresh.md
pub mod c_api;
mod controller_note;
mod cursor_read;
mod lua_export;
mod report_seal;
mod state;
mod status_write;
mod types;

pub use report_seal::{seal, section_find};
pub use state::STATE;
pub use status_write::status;
