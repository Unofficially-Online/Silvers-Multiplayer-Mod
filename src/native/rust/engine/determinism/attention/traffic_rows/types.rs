//! The C records shared with the join and the limits checked by the shell.
use x4::Cell;

/// No extra pass.
pub const OFF: i32 = 0;
/// Run the extra pass but suppress its writes.
pub const OBSERVE: i32 = 1;
/// Keep the extra pass's writes in place of the renderer's.
pub const VIEW: i32 = 2;
/// Maximum number of latched view points.
pub const VIEWS: usize = 8;
/// Entries in the unlocked queue history.
pub const QUEUES: usize = 4096;
/// Slots probed for a network's latest state.
pub const NOTES: usize = 2048;
/// Records accepted from a join package.
pub const RECEIVED: usize = 1024;
/// Switched objects followed in the first network.
pub const WATCHED: u32 = 4;
/// Events retained in the watch.
pub const EVENTS: i32 = 48;
/// Factor used to distribute network addresses and to mix lane words.
pub const HASH_FACTOR: u32 = 2_654_435_761;

/// The saver's entry in the open-addressed table under the active lock.
#[repr(C)]
pub struct Note {
    /// Network address used only on the saver.
    pub network: Cell<usize>,
    /// Portable zone key.
    pub zone: Cell<u64>,
    /// Objects switched on, one bit per object.
    pub mask: Cell<u64>,
    /// Number of objects, or the maximum unsigned value for an oversized network.
    pub count: Cell<u32>,
    /// Nonzero after the first observation.
    pub used: Cell<u32>,
}
x4::cell_struct!(Note { network, zone, mask, count, used });

/// A received network, written one field at a time before the count is published.
#[repr(C)]
pub struct Record {
    /// Portable zone key.
    pub zone: Cell<u64>,
    /// Objects requested by the saver.
    pub mask: Cell<u64>,
    /// Number of objects expected in that zone.
    pub count: Cell<u32>,
}
x4::cell_struct!(Record { zone, mask, count });

/// A watch event in the order reserved by the joining and movement threads.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Event {
    /// Issued tick.
    pub tick: u64,
    /// Thread which saw the event.
    pub thread: u32,
    /// Point in the restart, ready check or pass.
    pub stage: u8,
    /// First object's on byte.
    pub on: u8,
    /// First object's restart byte.
    pub marked: u8,
    /// Result of the ready check, zero at other stages.
    pub ready: u8,
}
x4::plain_struct!(Event { tick, thread, stage, on, marked, ready });
