//! Private diagnostic history. The pass, callbacks, join and watch keep their original C storage.
use x4::{Address, Cell};

use super::types::QUEUES;

/// The queue table is intentionally unlocked, just as in the C diagnostics.
#[repr(C, align(16))]
pub struct State {
    /// Object keys claimed by the movement threads.
    pub objects: Cell<[Address; QUEUES]>,
    /// Last queue sizes seen by those threads.
    pub counts: Cell<[u32; QUEUES]>,
}

/// Empty before the first arm.
pub static STATE: State =
    State { objects: Cell::new([Address::NULL; QUEUES]), counts: Cell::new([0; QUEUES]) };
