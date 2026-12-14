//! The module's own limits.

/// Ticks a place stays wanted after the map's last request (MFRESH_HISTORY).
pub const HISTORY_TICKS: u64 = 30;

/// A row's objects at most (MFRESH_OBJECTS).
pub const OBJECTS_MAX: u32 = 2048;
