//! What pilot attack keeps. Armed with the fire lease on the UI thread before the first tick (the kept C part);
//! the answers run on X4's simulation threads inside the step (counters Interlocked); the check every gate tick,
//! the restore at the stop; the status row from any thread.
use x4::{Address, AtomicI64, CText, Cell};

use super::c_api::{ClaimFactionFn, PLAYER_SLOTS, RelAddFn, RelSetFn, SingletonFn, ToldFn};

/// A counter per slot (index = slot number; [0] as each counter says).
pub type SlotCounts = [AtomicI64; PLAYER_SLOTS + 1];

/// The module's counters (C's volatile LONG64 patk_* counts; reset by the arming).
#[repr(C)]
pub struct Counts {
    /// Shots X4 already answered as its own player's.
    pub own: AtomicI64,
    /// Shots that stay the attacked-by path (nobody's player).
    pub group: AtomicI64,
    /// Shots answered as slot k's player's (index = slot).
    pub slot: SlotCounts,
    /// Attacks told to slot k's scripts in its scope.
    pub told: AtomicI64,
    /// Attacks on a slot's player when its scope could not open.
    pub unscoped: AtomicI64,
    /// Player-owned attack posts moved to the attacking slot's player.
    pub owner_posts: AtomicI64,
    /// Failed checks (the tick check stops on the first).
    pub failures: AtomicI64,
    /// Relation boosts at full weight: [0] X4's own yes, [k] slot k's leased gun.
    pub boost: SlotCounts,
    /// Shots X4 counts as stray.
    pub stray: AtomicI64,
    /// Player-owned attack posts seen.
    pub owner_calls: AtomicI64,
    /// The last such post's attacker ID.
    pub owner_last: AtomicI64,
    /// Owner answers that made a slot's own company X4's player faction (index = slot).
    pub company: SlotCounts,
    /// Player-owned attack posts moved to a slot's player for another ship of its company.
    pub fleet_posts: AtomicI64,
    /// Tellings run with the slot's faction as the player faction.
    pub faction: AtomicI64,
    /// Relation changes charged to a slot's own company ([1] player 1's own).
    pub relations: SlotCounts,
    /// Claims for a slot's own company (index = slot).
    pub claims: SlotCounts,
}

/// The tests' stand-ins for X4's answers (NULL: X4's own).
#[repr(C)]
pub struct Tests {
    /// The universe player.
    pub singleton: Cell<Option<SingletonFn>>,
    /// In place of slot k's scope and its forward.
    pub told: Cell<Option<ToldFn>>,
    /// X4's add_faction_relation.
    pub rel_add: Cell<Option<RelAddFn>>,
    /// X4's set_faction_relation.
    pub rel_set: Cell<Option<RelSetFn>>,
    /// Slot k's own faction.
    pub slot_faction: Cell<Option<ClaimFactionFn>>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The sites are ours and checked (the kept C part's arming and restore write it).
    pub installed: Cell<i32>,
    /// Every site was swapped to ours (the kept C part).
    pub done: Cell<i32>,
    /// The sites went back at the stop (the kept C part).
    pub restored: Cell<i32>,
    /// Pins checked: 0 not yet, 1 matched, -1 failed (the kept C part; tests reset it).
    pub pins_checked: Cell<i32>,
    /// The page near the sites with the stubs (the kept C part allocates it once and keeps it).
    pub page: Cell<Address>,
    /// "off", "armed", "pins", "page", "unwind", "cas", "site_changed" or "page_changed" (the status row).
    pub stage: Cell<CText>,
    /// The counters.
    pub counts: Counts,
    /// The tests' stand-ins.
    pub tests: Tests,
}

/// A zeroed per-slot counter row (each use is a new row).
const fn zero_slots() -> SlotCounts {
    [const { AtomicI64::new(0) }; PLAYER_SLOTS + 1]
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    done: Cell::new(0),
    restored: Cell::new(0),
    pins_checked: Cell::new(0),
    page: Cell::new(Address::NULL),
    stage: Cell::new(CText::of(c"off")),
    counts: Counts {
        own: AtomicI64::new(0),
        group: AtomicI64::new(0),
        slot: zero_slots(),
        told: AtomicI64::new(0),
        unscoped: AtomicI64::new(0),
        owner_posts: AtomicI64::new(0),
        failures: AtomicI64::new(0),
        boost: zero_slots(),
        stray: AtomicI64::new(0),
        owner_calls: AtomicI64::new(0),
        owner_last: AtomicI64::new(0),
        company: zero_slots(),
        fleet_posts: AtomicI64::new(0),
        faction: AtomicI64::new(0),
        relations: zero_slots(),
        claims: zero_slots(),
    },
    tests: Tests {
        singleton: Cell::new(None),
        told: Cell::new(None),
        rel_add: Cell::new(None),
        rel_set: Cell::new(None),
        slot_faction: Cell::new(None),
    },
};
