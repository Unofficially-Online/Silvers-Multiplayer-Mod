//! Everything the module keeps, in C's statics' types (tests read and set them by their C names).
//! Owners: the UI thread arms (before the first tick) and the stop restores; `on` and the counters are
//! Interlocked because X4's thread reads them in the filter.
use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag};

use super::c_api::{DestructorFn, PostFn};
use super::types::KINDS;

/// The module's state (C's vev_* statics).
#[repr(C, align(16))]
pub struct State {
    /// X4's PostEvent, set by the arm (a test sets its own).
    pub native_post: Cell<Option<PostFn>>,
    /// The four events' deleting destructor, set by the arm (a test sets its own).
    pub native_destructor: Cell<Option<DestructorFn>>,
    /// The image the vtables are compared in (pnat_base; a fake image in the tests).
    pub base: Cell<Address>,
    /// 1 while events are dropped: written by the arm and the stop (Interlocked), read by the filter.
    pub on: AtomicI32,
    /// The four calls point at the filter.
    pub installed: Flag,
    /// Why the last arming was refused ("-": it was not).
    pub why: Cell<CText>,
    /// Each site's original call bytes, kept by the install for the uninstall.
    pub patched: Cell<[[u8; 5]; KINDS]>,
    /// Events dropped per kind (Interlocked).
    pub dropped: [AtomicI64; KINDS],
    /// Events passed on to X4's PostEvent (Interlocked).
    pub passed: AtomicI64,
}

/// The one instance.
pub static STATE: State = State {
    native_post: Cell::new(None),
    native_destructor: Cell::new(None),
    base: Cell::new(Address::NULL),
    on: AtomicI32::new(0),
    installed: Flag::new(false),
    why: Cell::new(CText::of(c"-")),
    patched: Cell::new([[0; 5]; KINDS]),
    dropped: [const { AtomicI64::new(0) }; KINDS],
    passed: AtomicI64::new(0),
};
