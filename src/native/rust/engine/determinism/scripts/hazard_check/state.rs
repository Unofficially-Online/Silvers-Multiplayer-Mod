//! What hazard check keeps. Armed, checked and restored on the gate's threads; the Move wrappers run one at a time
//! on the UI thread (the player timer's); pilot_death writes the two patch records and reads the moving object.
use x4::{Address, AtomicI64, CText, Cell, Flag};

use super::types::{CLICK_BYTES, INDEXES, POST_BYTES, POST_ORIGINAL};

/// The calls of the Move wrappers and what they found (UI thread).
pub struct Counters {
    /// Move calls wrapped.
    pub calls: Cell<u64>,
    /// Calls inside an admitted tick.
    pub admitted: Cell<u64>,
    /// Calls outside one (the blocking values).
    pub blocked: Cell<u64>,
    /// Checks X4 made (the check deadline changed).
    pub checks: Cell<u64>,
    /// Checks that warned.
    pub warnings: Cell<u64>,
    /// Clicks X4 made (the click deadline changed).
    pub clicks: Cell<u64>,
    /// Music holds moved onto real time.
    pub held: Cell<u64>,
    /// Calls whose player fields or clock could not be read.
    pub unreadable: Cell<u64>,
    /// The tick of the last check.
    pub last_check: Cell<u64>,
    /// The fold of every check and click by tick and place.
    pub set: Cell<u64>,
}

/// The counters per place of the player timer's table (UI thread).
pub struct ByIndex {
    /// Checks per place.
    pub checks: Cell<[u64; INDEXES]>,
    /// Clicks per place.
    pub clicks: Cell<[u64; INDEXES]>,
    /// The tick of each place's last check tick (once per object a tick).
    pub tick: Cell<[u64; INDEXES]>,
}

/// What the last wrapper before a Move wrote (one call at a time: the UI thread).
pub struct Written {
    /// The check deadline written.
    pub due: Cell<f64>,
    /// The click deadline written.
    pub click: Cell<f64>,
    /// The before wrapper wrote both deadlines.
    pub wrote: Flag,
    /// It wrote "check now" (a check tick).
    pub due_tick: Flag,
}

/// The two sites of the pinned block pilot_death re-points; it writes these (and C tests read them).
pub struct Patches {
    /// X4's bytes at the signal post's load (constant).
    pub post_original: Cell<[u8; POST_BYTES]>,
    /// pilot_death's bytes there.
    pub post_patched: Cell<[u8; POST_BYTES]>,
    /// X4's bytes at the click's sound call.
    pub click_original: Cell<[u8; CLICK_BYTES]>,
    /// pilot_death's bytes there.
    pub click_patched: Cell<[u8; CLICK_BYTES]>,
    /// pilot_death's post patch is in (C int, written by pilot_death).
    pub post_ours: Cell<i32>,
    /// pilot_death's click patch is in (C int, written by pilot_death).
    pub click_ours: Cell<i32>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The Move wrappers are installed in the player timer (UI thread at arm and restore).
    pub installed: Flag,
    /// Restored at the stop.
    pub restored: Flag,
    /// Failures the gate tick found (Interlocked).
    pub failures: AtomicI64,
    /// The calls and what they found.
    pub counters: Counters,
    /// The counters per place.
    pub by_index: ByIndex,
    /// What the last before wrapper wrote.
    pub written: Written,
    /// Tests only: a clock in place of X4's real time (None in the game).
    pub clock_override: Cell<Option<extern "C" fn() -> f64>>,
    /// Where arming or the last check stopped ("idle", "timer", "pins", "armed", "timer_lost", "block_changed").
    pub stage: Cell<CText>,
    /// pilot_death's two patch records.
    pub patches: Patches,
    /// The player object whose Move runs now (null between the wrappers): pilot_death's click wrapper asks.
    pub moving: Cell<Address>,
}

/// The one state.
pub static STATE: State = State {
    installed: Flag::new(false),
    restored: Flag::new(false),
    failures: AtomicI64::new(0),
    counters: Counters {
        calls: Cell::new(0),
        admitted: Cell::new(0),
        blocked: Cell::new(0),
        checks: Cell::new(0),
        warnings: Cell::new(0),
        clicks: Cell::new(0),
        held: Cell::new(0),
        unreadable: Cell::new(0),
        last_check: Cell::new(0),
        set: Cell::new(0),
    },
    by_index: ByIndex {
        checks: Cell::new([0; INDEXES]),
        clicks: Cell::new([0; INDEXES]),
        tick: Cell::new([0; INDEXES]),
    },
    written: Written {
        due: Cell::new(0.0),
        click: Cell::new(0.0),
        wrote: Flag::new(false),
        due_tick: Flag::new(false),
    },
    clock_override: Cell::new(None),
    stage: Cell::new(CText::of(c"idle")),
    patches: Patches {
        post_original: Cell::new(POST_ORIGINAL),
        post_patched: Cell::new([0; POST_BYTES]),
        click_original: Cell::new([0; CLICK_BYTES]),
        click_patched: Cell::new([0; CLICK_BYTES]),
        post_ours: Cell::new(0),
        click_ours: Cell::new(0),
    },
    moving: Cell::new(Address::NULL),
};
