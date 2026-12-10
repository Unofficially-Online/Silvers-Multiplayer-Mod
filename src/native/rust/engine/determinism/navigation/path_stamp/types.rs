//! Path stamp's kinds, modes and the sizes it takes from X4's controller and pathing-state layout.
use x4::data::{navigation_controller, pathing_state};

/// path_determinism's table length (C: PATH_DET_CAPACITY), compared with the C at every test program's start.
pub const CAPACITY: usize = 131_072;

/// gate.path_parallel's 'stamp': the plain stamps are made (C: PSTAMP_ON).
pub const MODE_ON: i32 = 1;
/// gate.path_parallel's 'check': kinds recorded and compared with the whole walk (C: PSTAMP_CHECK).
pub const MODE_CHECK: i32 = 2;

/// The waypoint time's limit until arming reads the running build's (C's initial pstamp_limit).
pub const LIMIT_DEFAULT: f64 = -0.9999;

/// The FNV-1a offset basis both walk hashes start from.
pub const FNV_BASIS: u64 = 14_695_981_039_346_656_037;

/// How far ahead the controllers' lines are prefetched.
pub const PREFETCH_CONTROLLER: usize = 16;
/// How far ahead the banks' state and transition entries are prefetched.
pub const PREFETCH_BANK: usize = 8;

/// Bytes of one bank's transition entry (the pending word at its start).
pub const ENTRY_BYTES: usize = navigation_controller::proposed::TRANSITION_ENTRY_SIZE as usize;
/// A bank's event bytes 'check' compares: the waypoint time up to the notified byte.
pub const EVENT_BYTES: usize = pathing_state::NOTIFIED.offset + 1 - pathing_state::APPROACHING_WAYPOINT_TIME;
/// The controller's bytes 'check' compares around X4's refresh.
pub const COMPARE_BYTES: usize = navigation_controller::REFRESH_COMPARE_SIZE as usize;

/// What X4's refresh would do with a controller (C: PSTAMP_PLAIN, _CURRENT, _STALE, _EVENT).
#[derive(Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum Kind {
    /// Only the time and the bank would be stored: stamped here.
    Plain = 0,
    /// Already refreshed from this bank.
    Current = 1,
    /// The step's time is not past the controller's refresh time.
    Stale = 2,
    /// It would post events (or is not set up): X4's refresh runs for it.
    Event = 3,
}

impl Kind {
    /// The byte C keeps in pstamp_kinds.
    pub const fn byte(self) -> u8 {
        self as u8
    }
}
