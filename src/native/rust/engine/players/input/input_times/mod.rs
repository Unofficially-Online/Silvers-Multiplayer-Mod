//! Input times: where an own input's time goes, from the moment X4 reads the device to the step that uses it.
//! Marks each capture tick's stages (keys, mouse, capture, send, permit) by the performance counter and, at the
//! apply, adds the intervals to histograms of 0.5 ms bins up to 800 ms. A measurement: it reads the clock only.
//! Turn on: always with native_gate_pilot_stock; the probe asks for the INPUT_TIMES row every 600 steps.
//! Limits: a ring of 64 ticks; the histograms are cleared at each row.
//! History: docs/native/history/input_times.md
pub mod c_api;
mod lua_export;
mod marks_log;
mod state;
mod status_write;
mod types;

pub use marks_log::{apply, mark, share, span, start};
pub use state::STATE;
pub use status_write::status;
pub use types::{Span, Stage};
