//! A signal names the display for one later frame, without opening a player scope or claiming the cue.
use x4::Cell;

/// Keep the most recent sixteen distinct cue IDs.
pub const LIMIT: usize = 16;
/// A normal signal is checked immediately or in one of the next two ticks.
pub const TICKS: u64 = 2;

/// One pending signal, in insertion order.
#[derive(Clone, Copy)]
struct Signal {
    /// Static cue identity.
    id: u64,
    /// Tick of the latest signal for this cue.
    tick: u64,
    /// Display named by the sending frame.
    slot: u32,
}

/// Records above count are inactive and overwritten before being read.
pub struct Pending {
    /// Live prefix, reset on arming and restoration.
    pub count: Cell<u32>,
    /// The frame thread alone updates these records.
    entries: Cell<[Signal; LIMIT]>,
}

impl Pending {
    /// No notifications can cross sessions.
    pub const fn new() -> Self {
        Self { count: Cell::new(0), entries: Cell::new([Signal { id: 0, tick: 0, slot: 0 }; LIMIT]) }
    }

    /// Remove a consumed record, preserving the insertion order of the others.
    fn remove(&self, index: usize) {
        let end = self.count.get() - 1;
        self.count.set(end);
        for i in index..end as usize {
            self.entries.set_at(i, self.entries.at(i + 1));
        }
    }

    /// Update in place or discard the oldest distinct cue at capacity (C: mdp_signal_note).
    pub fn note(&self, id: u64, slot: u32, tick: u64) {
        let count = self.count.get() as usize;
        let entry = Signal { id, tick, slot };
        if let Some(i) = (0..count).find(|&i| self.entries.at(i).id == id) {
            self.entries.set_at(i, entry);
            return;
        }
        if count == LIMIT {
            self.remove(0);
        }
        let i = self.count.get();
        self.entries.set_at(i as usize, entry);
        self.count.set(i + 1);
    }

    /// A stale signal is consumed too, but names no display (C: mdp_signal_shift).
    pub fn take(&self, id: u64, tick: u64) -> u32 {
        for i in 0..self.count.get() as usize {
            let entry = self.entries.at(i);
            if entry.id == id {
                self.remove(i);
                return if tick.wrapping_sub(entry.tick) <= TICKS { entry.slot } else { 0 };
            }
        }
        0
    }
}

/// Delayed script frames must keep their simulation owner and consume their display target once.
#[cfg(test)]
mod tests {
    use super::{LIMIT, Pending, TICKS};

    /// A repeated cue refreshes the tick and owner. Other cues and expired notes cannot steal it.
    #[test]
    fn bounded_and_once() {
        let pending = Pending::new();
        pending.note(4, 2, 30);
        pending.note(4, 8, 31);
        assert_eq!(pending.count.get(), 1);
        assert_eq!(pending.take(7, 32), 0);
        assert_eq!(pending.take(4, 31 + TICKS), 8);
        assert_eq!(pending.take(4, 31 + TICKS), 0);
        pending.note(9, 1, 32);
        assert_eq!(pending.take(9, 33 + TICKS), 0);
        assert_eq!(pending.count.get(), 0);
        for id in 1..=LIMIT as u64 + 1 {
            pending.note(id, 3, 40);
        }
        assert_eq!(pending.count.get() as usize, LIMIT);
        assert_eq!(pending.take(1, 40), 0);
        assert_eq!(pending.take(2, 40), 3);
        assert_eq!(pending.take(LIMIT as u64 + 1, 42), 3);
    }
}
