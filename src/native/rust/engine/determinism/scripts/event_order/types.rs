//! A pass's run, entry and mark, the census row, the run classes and the limits (C's event_order/types.h).
use x4::data::event_system;

/// Batch slots (C's EVENT_ORDER_CAPACITY).
pub const CAPACITY: usize = event_system::DUE_EVENT_BATCH_CAPACITY as usize;
/// A batch slot's bytes (C's EVENT_ORDER_STRIDE).
pub const STRIDE: usize = event_system::DUE_EVENT_SLOT_SIZE as usize;
/// The census ring's rows (C's EVENT_ORDER_ROWS).
pub const ROWS: usize = 65536;
/// The rows' window in ticks at most (C's EVENT_ORDER_ROW_TICKS_MAX).
pub const ROW_TICKS_MAX: u32 = 600;
/// Prime of the order hash (FNV-1a 64).
pub const HASH_PRIME: u64 = 1099511628211;
/// A vtable outside the image (C's 0xffffffff).
pub const FOREIGN: u32 = u32::MAX;

/// Run classes (C's EVENT_ORDER_*): a saved ID.
pub const SAVED: u32 = 0;
/// A runtime ID only.
pub const RUNTIME: u32 = 1;
/// A cleared source.
pub const NONE: u32 = 2;
/// A created ID (portable keys on).
pub const CREATED: u32 = 3;

/// One run of consecutive entries of one source (C's event_order_run).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Run {
    /// The first entry's time as an order key.
    pub time: u64,
    /// Its saved, created or runtime ID.
    pub id: u64,
    /// The source.
    pub source: usize,
    /// Its first entry's index in the pass.
    pub first: u32,
    /// Its entries.
    pub length: u32,
    /// Its class.
    pub klass: u32,
    /// Its vtable as an image RVA (FOREIGN outside).
    pub kind: u32,
}

/// A batch entry as read (C's event_order_entry).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Entry {
    /// The source.
    pub source: usize,
    /// The event.
    pub event: usize,
    /// The due time's bits.
    pub time: u64,
}

/// An ordered slot's mark (C's event_order_mark).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Mark {
    /// The event ordered into the slot (NULL: none).
    pub event: usize,
    /// Its time's bits.
    pub time: u64,
    /// The pass's end.
    pub end: u64,
}

/// A census row (C's event_order_row_t).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Row {
    /// The source's ID.
    pub id: u64,
    /// The due time's bits.
    pub due: u64,
    /// The delivering thread's game time's bits.
    pub now: u64,
    /// The pass.
    pub pass: u32,
    /// The batch slot.
    pub slot: u32,
    /// The tick.
    pub tick: u32,
    /// The source's vtable RVA.
    pub source_type: u32,
    /// The event's vtable RVA.
    pub event_type: u32,
    /// The boot phase.
    pub phase: u8,
    /// The source's class.
    pub klass: u8,
}
