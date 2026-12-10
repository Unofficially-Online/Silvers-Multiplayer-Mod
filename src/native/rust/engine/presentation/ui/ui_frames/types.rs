//! UI frames' modes, frame kinds and own limits.
use x4::data;

/// Mode off: nothing runs (UIF_OFF).
pub const MODE_OFF: i32 = 0;
/// Mode on: the passes run (UIF_ON).
pub const MODE_ON: i32 = 1;
/// Mode observe: the measurement only (UIF_OBSERVE).
pub const MODE_OBSERVE: i32 = 2;

/// Bytes of one drawn view entry (X4's view entry size, UIF_ENTRY).
pub const ENTRY_BYTES: usize = data::view_entry_vector::proposed::ENTRY_SIZE as usize;

/// A step's own frame (UIF_STEP).
pub const KIND_STEP: usize = 0;
/// A render-only frame (UIF_RENDER).
pub const KIND_RENDER: usize = 1;
/// A midstep frame (UIF_MID).
pub const KIND_MID: usize = 2;

/// The stop reason of a nested pass (UIF_STOP_REASON).
pub const STOP_REASON: u32 = 244;
/// The map cameras a pass looks at, at most (UIF_CAMERAS_MAX).
pub const CAMERAS_MAX: u32 = 32;
/// The holomap's own floor: a smaller step does nothing (UIF_DT_MIN; a float macro: not in `constants`).
pub const DT_MIN: f64 = 1e-4;
/// More than this to catch up is the step's own (UIF_DT_MAX; a float macro: not in `constants`).
pub const DT_MAX: f64 = 0.5;
/// The budget's margin for a UI pass in a midstep (UIF_UI_MARGIN_US).
pub const UI_MARGIN_US: u64 = 1000;
