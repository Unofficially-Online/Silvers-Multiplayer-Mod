//! Pilot travel's own constants (C: the PTRV_* values of ours).

/// The stop reason a lost site or vtable entry reports (PTRV_STOP_REASON; gate.c stops with it).
pub const STOP_REASON: u32 = 238;
/// A site that calls the travel start (PTRV_KIND_START).
pub const KIND_START: u32 = 0;
/// A site that calls the travel stop (PTRV_KIND_STOP).
pub const KIND_STOP: u32 = 1;
/// A site that calls the travel disrupt (PTRV_KIND_DISRUPT).
pub const KIND_DISRUPT: u32 = 2;
/// A post on the player inside those routines (PTRV_KIND_POST).
pub const KIND_POST: u32 = 3;
/// The rows the status keeps (PTRV_ROWS).
pub const ROWS: usize = 16;
/// The room for one posted event's copy (C's `_Alignas(16) unsigned char copy[0x20]`).
pub const EVENT_COPY_BYTES: usize = 0x20;
/// The floats of the velocity the cruise speed answers (linear x y z w, then the angular four).
pub const SPEED_FLOATS: usize = 8;
/// Below this an input counts as zero, and a velocity as none (the C's 0.0001f).
pub const NEAR_ZERO: f32 = 0.0001;
/// The delivery window when X4's own value cannot be read (the C's default 0.0001 s).
pub const DEFAULT_EPSILON_SECONDS: f64 = 0.0001;
