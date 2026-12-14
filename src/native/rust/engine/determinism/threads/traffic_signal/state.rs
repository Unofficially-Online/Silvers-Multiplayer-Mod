//! What traffic signal keeps. Armed on the UI thread, checked every gate tick, restored at the stop; `any` is read
//! by the gate's patch view on any thread; the stubs count into the record behind the page; the tests set the
//! SetEvent stand-in.
use x4::{Address, AtomicI32, CText, Cell, Flag};

use super::c_api::Live;
use super::types::{CALL, SITES};

/// Traffic signal's state (C's tsig_* variables).
#[repr(C, align(16))]
pub struct State {
    /// The stubs' page and the record's page behind it (allocated once, never freed).
    pub page: Cell<Address>,
    /// The record behind the stubs (page + PAGE), set by the arm.
    pub live: Live,
    /// Each site's six bytes as X4 had them (the arm).
    pub original: Cell<[[u8; CALL]; SITES]>,
    /// Each site's six bytes as ours (the arm).
    pub patched: Cell<[[u8; CALL]; SITES]>,
    /// A site may hold our call: the gate's patch view is on (Interlocked).
    pub any: AtomicI32,
    /// The sites hold our calls.
    pub installed: Flag,
    /// The last restore put every site back.
    pub restored: Flag,
    /// No site was found changed since the arm.
    pub intact: Flag,
    /// Switch tries that found a thread inside the call.
    pub busy: Cell<u32>,
    /// Sites found changed (no stop).
    pub failures: Cell<u64>,
    /// What happened last: a stage or the failure's name.
    pub stage: Cell<CText>,
    /// Tests only: what X4's SetEvent import holds (NULL: kernel32's SetEvent).
    pub set_event_test: Cell<Address>,
}

/// The one state.
pub static STATE: State = State {
    page: Cell::new(Address::NULL),
    live: Live::new(),
    original: Cell::new([[0; CALL]; SITES]),
    patched: Cell::new([[0; CALL]; SITES]),
    any: AtomicI32::new(0),
    installed: Flag::new(false),
    restored: Flag::new(false),
    intact: Flag::new(false),
    busy: Cell::new(0),
    failures: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    set_event_test: Cell::new(Address::NULL),
};
