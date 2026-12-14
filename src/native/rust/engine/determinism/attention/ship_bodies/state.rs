//! Everything the module keeps: one `State` in C's types (C tests and core/gate.c read it by the C names).
//!
//! Owners: the arm, the install and the stop write on the UI thread, `check_why` the gate tick; the four counters
//! are counted by the rule on X4's simulation threads (atomic). Never a `&mut` into the state.
use x4::patch::CodePage;
use x4::{AtomicI64, CText, Cell, Flag};

use super::c_api::Functions;
use super::types::{FAR_SITE_BYTES, PAGE_BYTES, ZONE_SITE_BYTES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// gate.ship_bodies() armed it.
    pub armed: Flag,
    /// Both sites are ours; the rule answers (cleared first at the stop).
    pub installed: Flag,
    /// Why arming or the stop failed ("-" none).
    pub why: Cell<CText>,
    /// Why the tick check failed ("-" none).
    pub check_why: Cell<CText>,
    /// Our stub page near the image (allocated once, never freed).
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// The anchor-zone site's bytes while ours.
    pub zone_patched: Cell<[u8; ZONE_SITE_BYTES]>,
    /// The far site's bytes while ours.
    pub far_patched: Cell<[u8; FAR_SITE_BYTES]>,
    /// The rule was asked (any simulation thread).
    pub asks: AtomicI64,
    /// It said yes (any simulation thread).
    pub near: AtomicI64,
    /// The ship was a view point's own (any simulation thread).
    pub own_ship: AtomicI64,
    /// The asking thread had no game time (any simulation thread).
    pub no_time: AtomicI64,
    /// X4's functions and data the rule uses (the pins fill them; tests fill fakes).
    pub functions: Cell<Functions>,
}

/// The module's state.
pub static STATE: State = State {
    armed: Flag::new(false),
    installed: Flag::new(false),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    page: Cell::new(None),
    zone_patched: Cell::new([0; ZONE_SITE_BYTES]),
    far_patched: Cell::new([0; FAR_SITE_BYTES]),
    asks: AtomicI64::new(0),
    near: AtomicI64::new(0),
    own_ship: AtomicI64::new(0),
    no_time: AtomicI64::new(0),
    functions: Cell::new(Functions::NONE),
};
