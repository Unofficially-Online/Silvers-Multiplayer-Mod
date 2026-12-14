//! Private staging and scratch buffers used on the frame/UI thread. C owns both m5 records and the ship mask.
use x4::Cell;

use super::types::{
    CONSUMED_CAP, FireSlot, HELD_BYTES, HIT_HEADER, HIT_RING_SIZE, HIT_ROW, SLOTS, UI_RING_SIZE, UiEntry,
};

/// The joiner's staging area and the saver's hit buffer.
#[repr(C, align(16))]
pub struct State {
    /// A complete m5 entry was read.
    pub seen: Cell<bool>,
    /// A complete dh entry was read.
    pub held_seen: Cell<bool>,
    /// Slot one's held keys.
    pub held: Cell<[u8; HELD_BYTES]>,
    /// Carried UI replay sections.
    pub ui: [[Cell<UiEntry>; UI_RING_SIZE]; SLOTS],
    /// Carried hit ticks.
    pub tick: Cell<[u64; HIT_RING_SIZE]>,
    /// Published counts of carried claims.
    pub count: Cell<[u32; HIT_RING_SIZE]>,
    /// Staged claims kept as their exact bytes.
    pub hits: [Cell<[u8; HIT_ROW]>; HIT_RING_SIZE],
    /// Consumed projectile keys.
    pub consumed: Cell<[u8; CONSUMED_CAP * 8]>,
    /// Published number of keys.
    pub consumed_count: Cell<u32>,
    /// Guns bound during the checks, installed only after the other tables.
    pub fire: Cell<[FireSlot; SLOTS]>,
    /// The saver's hit header and claims.
    pub outgoing: Cell<[u8; HIT_HEADER + HIT_ROW]>,
    /// The joiner's hit entry before its count and tick have been checked.
    pub incoming: Cell<[u8; HIT_HEADER + HIT_ROW]>,
    /// Carried claims followed by this client's claims at the same tick.
    pub merged: Cell<[u8; HIT_ROW]>,
}

/// All buffers start empty and keep their addresses across saves and resumes.
pub static STATE: State = State {
    seen: Cell::new(false),
    held_seen: Cell::new(false),
    held: Cell::new([0; HELD_BYTES]),
    ui: [const { [const { Cell::new(UiEntry::ZERO) }; UI_RING_SIZE] }; SLOTS],
    tick: Cell::new([0; HIT_RING_SIZE]),
    count: Cell::new([0; HIT_RING_SIZE]),
    hits: [const { Cell::new([0; HIT_ROW]) }; HIT_RING_SIZE],
    consumed: Cell::new([0; CONSUMED_CAP * 8]),
    consumed_count: Cell::new(0),
    fire: Cell::new([FireSlot::ZERO; SLOTS]),
    outgoing: Cell::new([0; HIT_HEADER + HIT_ROW]),
    incoming: Cell::new([0; HIT_HEADER + HIT_ROW]),
    merged: Cell::new([0; HIT_ROW]),
};
