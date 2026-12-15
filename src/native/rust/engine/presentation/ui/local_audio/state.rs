//! What local audio keeps: the hook's state (frame thread at arming and at the stop; kept C writes the page and
//! the sites), the last space music given, the counters (any thread, atomic as C's Interlocked), X4's functions.
use core::ffi::c_int;
use core::sync::atomic::AtomicI64;

use x4::{Address, CText, Cell};

use super::c_api::{Functions, TakeFn, ThreadTestFn};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The hook decides (gate.local_audio(1) armed it; the stop clears it).
    pub on: Cell<c_int>,
    /// The three sites are ours (kept C's arm sets it; the restore clears it).
    pub installed: Cell<c_int>,
    /// Why arming or the restore failed ("-" when it did not).
    pub why: Cell<CText>,
    /// This module's near page (kept C's arm takes it from pilot_slots).
    pub page: Cell<Address>,
    /// The music entry's jump to the page (kept C's arm writes it).
    pub music_patched: Cell<[u8; 5]>,
    /// X4's call of the collect sound as it was (kept C's arm reads it).
    pub sound_original: Cell<[u8; 5]>,
    /// The collect sound's call to the page (kept C's arm writes it).
    pub sound_patched: Cell<[u8; 5]>,
    /// The take's call to the page and its pad byte (kept C's arm writes it).
    pub take_patched: Cell<[u8; 6]>,
    /// The space music this client's own slot was last given (frame thread).
    pub last: Cell<u64>,
    /// A fault in the walk: no more walks on this client (frame thread).
    pub walk_off: Cell<c_int>,
    /// Music calls (any thread).
    pub calls: AtomicI64,
    /// Music calls about this client's own player.
    pub own: AtomicI64,
    /// Music calls about another player, dropped.
    pub dropped: AtomicI64,
    /// Music calls from elsewhere, passed.
    pub other: AtomicI64,
    /// Space music started for this client's own slot (frame thread).
    pub spaces: AtomicI64,
    /// Faults in the walk.
    pub walk_faults: AtomicI64,
    /// X4's collect sounds played (simulation thread).
    pub collect_p1: AtomicI64,
    /// X4's collect sounds dropped: another client's player collected.
    pub collect_dropped: AtomicI64,
    /// Collect sounds played for this client's own seated ship.
    pub collect_own: AtomicI64,
    /// Enable the additional guest listener.
    pub alert_on: Cell<c_int>,
    /// Native alerts played for this client.
    pub alert_own: AtomicI64,
    /// Alerts for another client.
    pub alert_dropped: AtomicI64,
    /// Sounds unrelated to a player.
    pub alert_other: AtomicI64,
    /// Extra guest listener calls.
    pub alert_runs: AtomicI64,
    /// Guest alerts handled by the original listener.
    pub alert_x4: AtomicI64,
    /// X4's functions (the pins fill them), or a test's.
    pub functions: Cell<Functions>,
    /// Tests: 1 on the frame thread.
    pub thread_test: Cell<Option<ThreadTestFn>>,
    /// Tests: the drop's take.
    pub take_test: Cell<Option<TakeFn>>,
}

/// The one state.
pub static STATE: State = State {
    on: Cell::new(0),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    page: Cell::new(Address::new(0)),
    music_patched: Cell::new([0; 5]),
    sound_original: Cell::new([0; 5]),
    sound_patched: Cell::new([0; 5]),
    take_patched: Cell::new([0; 6]),
    last: Cell::new(0),
    walk_off: Cell::new(0),
    calls: AtomicI64::new(0),
    own: AtomicI64::new(0),
    dropped: AtomicI64::new(0),
    other: AtomicI64::new(0),
    spaces: AtomicI64::new(0),
    walk_faults: AtomicI64::new(0),
    collect_p1: AtomicI64::new(0),
    collect_dropped: AtomicI64::new(0),
    collect_own: AtomicI64::new(0),
    alert_on: Cell::new(0),
    alert_own: AtomicI64::new(0),
    alert_dropped: AtomicI64::new(0),
    alert_other: AtomicI64::new(0),
    alert_runs: AtomicI64::new(0),
    alert_x4: AtomicI64::new(0),
    functions: Cell::new(Functions::NONE),
    thread_test: Cell::new(None),
    take_test: Cell::new(None),
};
