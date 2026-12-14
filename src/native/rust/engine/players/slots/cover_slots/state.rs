//! What cover slots keeps in Rust. The keys run inside the simulation step (a slot's scope), the readers on X4's
//! UI thread, the rows on the UI thread; counters are Interlocked. The kept C part owns the page, the entries,
//! X4's function table and the arming state (c_shared.h).
use x4::{AtomicI64, Cell};

use super::c_api::{PLAYER_SLOTS, ViewFn};
use super::types::{LAST_KEY_BYTES, READERS};

/// The module's counters (C's volatile LONG64 pcov_* counts).
#[repr(C)]
pub struct Counts {
    /// Keys walked to X4's player handler: [0] cover, [1] stance.
    pub keys: [AtomicI64; 2],
    /// Keys walked per slot (index = slot number).
    pub key_slots: [AtomicI64; PLAYER_SLOTS + 1],
    /// Notices shown on this client (the slot's own).
    pub shown: AtomicI64,
    /// Notices held back (another client's slot).
    pub held: AtomicI64,
    /// Keys with nothing to do (no player, no ship, nothing coverable, no stance).
    pub none: AtomicI64,
    /// Faults caught in a key's restated case.
    pub faults: AtomicI64,
    /// Reader answers for slot k's player, per reader.
    pub reads_slot: [AtomicI64; READERS],
    /// Reader calls passed on to X4's own function, per reader.
    pub reads_stock: [AtomicI64; READERS],
}

/// The tests' stand-ins.
#[repr(C)]
pub struct Tests {
    /// This client's own slot (0: pilot_stock's capture slot, else 1).
    pub own_slot: Cell<u32>,
    /// The presentation's player in place of the readers' own pick.
    pub view: Cell<Option<ViewFn>>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The counters.
    pub counts: Counts,
    /// The notice state of each slot's last cover key (2 on, 0x14 off, 0x22 none; index = slot), written by the key.
    pub last_state: Cell<[u8; PLAYER_SLOTS + 1]>,
    /// Each slot's last cover key as X4 left it: its ship's pilot (P the player, n another, 0 nobody), then whether
    /// the ship and the player wear a cover (y/n), NUL; written by the key, read by the look row.
    pub last_key: Cell<[[u8; LAST_KEY_BYTES]; PLAYER_SLOTS + 1]>,
    /// The tests' stand-ins.
    pub tests: Tests,
}

/// The one state of the module.
pub static STATE: State = State {
    counts: Counts {
        keys: [const { AtomicI64::new(0) }; 2],
        key_slots: [const { AtomicI64::new(0) }; PLAYER_SLOTS + 1],
        shown: AtomicI64::new(0),
        held: AtomicI64::new(0),
        none: AtomicI64::new(0),
        faults: AtomicI64::new(0),
        reads_slot: [const { AtomicI64::new(0) }; READERS],
        reads_stock: [const { AtomicI64::new(0) }; READERS],
    },
    last_state: Cell::new([0; PLAYER_SLOTS + 1]),
    last_key: Cell::new([[0; LAST_KEY_BYTES]; PLAYER_SLOTS + 1]),
    tests: Tests { own_slot: Cell::new(0), view: Cell::new(None) },
};
