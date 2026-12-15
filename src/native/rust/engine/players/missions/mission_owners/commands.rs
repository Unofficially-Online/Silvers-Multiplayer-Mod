//! A fleet ship calls the last slot to give it orders. This local lookup affects only the
//! screen and audio chosen for its crew, including when a joining client has no history.
use x4::{Address, Cell, Ordering};

use super::c_api;
use super::frames_resolve::show_slot;
use super::state::{STATE, count};
use super::types::{FRAME_AI_SHOW_SHIFT, FRAME_SLOT_BITS, SLOTS_U32};

/// Maximum number of distinct ships tracked between loads.
pub const MAX: usize = 64;
/// The AI frame carries the ordering slot in the same bits used for a seated player.
pub const SHOW: u32 = 1 << 28;

/// The component address disambiguates recycled runtime IDs.
#[derive(Clone, Copy)]
struct Ship {
    /// Runtime component ID.
    id: u64,
    /// Address when the command was applied.
    object: Address,
    /// Slot to notify.
    slot: u32,
}

/// Unused record.
const EMPTY: Ship = Ship { id: 0, object: Address::NULL, slot: 0 };

/// Updating one ship in place does not evict another.
pub struct Commands {
    /// Entries in insertion order.
    ships: Cell<[Ship; MAX]>,
    /// Next distinct ship replaces this position.
    next: Cell<usize>,
}

impl Commands {
    /// Start each world without recorded orders.
    pub const fn new() -> Self {
        Self { ships: Cell::new([EMPTY; MAX]), next: Cell::new(0) }
    }

    /// Record a successful call on a verified ship.
    fn record(&self, id: u64, object: Address, slot: u32) {
        let index = (0..MAX).find(|&i| self.ships.at(i).id == id).unwrap_or_else(|| {
            let next = self.next.get();
            self.next.set((next + 1) % MAX);
            next
        });
        self.ships.set_at(index, Ship { id, object, slot });
    }

    /// Ignore stale addresses, including a component that has disappeared.
    fn owner(&self, object: Address, resolve: impl Fn(u64) -> Address) -> u32 {
        if !object.is_null() {
            for i in 0..MAX {
                let ship = self.ships.at(i);
                if ship.id != 0 && ship.object == object && resolve(ship.id) == object {
                    return ship.slot;
                }
            }
        }
        0
    }
}

/// Reset command history and per-world diagnostics.
pub fn reset() {
    STATE.commands.ships.fill(EMPTY);
    STATE.commands.next.set(0);
    STATE.counts.cmd_notes.store(0, Ordering::SeqCst);
    STATE.counts.cmd_frames.store(0, Ordering::SeqCst);
}

/// At replay, only real ships acquire an answering player.
pub fn note(slot: u32, runtime: u64) {
    if c_api::armed() == 0 || !(1..=SLOTS_U32).contains(&slot) || runtime == 0 {
        return;
    }
    let object = c_api::command_component(runtime);
    if !object.is_null() && c_api::command_ship(object) != 0 {
        STATE.commands.record(runtime, object, slot);
        count(&STATE.counts.cmd_notes);
    }
}

/// The last ordering player for a live ship.
pub fn slot_of(object: Address) -> u32 {
    STATE.commands.owner(object, |id| c_api::command_component(id))
}

/// An existing scope takes priority even when it does not name a presentation slot.
pub fn present_slot() -> u32 {
    let slot = show_slot();
    if slot != 0 || c_api::scope_slot() != 0 {
        return slot;
    }
    (1..=SLOTS_U32).find(|&s| STATE.cmd_show_depth.at(s as usize) != 0).unwrap_or(0)
}

/// Pop the tagged AI frame without closing any player scope.
pub fn leave(code: u32) {
    let k = (code >> FRAME_AI_SHOW_SHIFT) & FRAME_SLOT_BITS;
    if (1..=SLOTS_U32).contains(&k) {
        let depth = STATE.cmd_show_depth.at(k as usize);
        if depth != 0 {
            STATE.cmd_show_depth.set_at(k as usize, depth - 1);
        }
    }
}

/// The table depends only on applied orders and live identity.
#[cfg(test)]
mod tests {
    use super::*;

    /// Reassignment leaves the cursor alone. A full rotation evicts the oldest distinct ship.
    #[test]
    fn update_and_evict() {
        let table = Commands::new();
        let first = Address::new(1);
        table.record(9, first, 2);
        table.record(9, first, 3);
        assert_eq!(table.owner(first, |_| first), 3);
        assert_eq!(table.owner(first, |_| Address::new(2)), 0);
        for i in 1..MAX {
            table.record(9 + i as u64, Address::new(i + 1), 1);
        }
        assert_eq!(table.owner(first, |_| first), 3);
        table.record(99, Address::new(99), 1);
        assert_eq!(table.owner(first, |_| first), 0);
    }
}
