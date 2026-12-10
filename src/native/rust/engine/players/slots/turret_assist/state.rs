//! What turret assist keeps: armed and installed, why not, the page and the site's bytes, the counters (the rule
//! runs on any thread the ship's update runs on: interlocked), X4's two functions (or a test's).
use x4::{Address, AtomicI64, CText, Cell, c::Opaque};

use super::c_api::Functions;
use super::types::{SITE_BYTES, SLOTS};

/// The module's state (C's statics of players/slots/turret_assist.h).
#[repr(C, align(16))]
pub struct State {
    /// gate.turret_assist succeeded (tast_armed).
    pub armed: Cell<i32>,
    /// The site is ours and the rule answers (tast_installed; gate.c reads it).
    pub installed: Cell<i32>,
    /// Why arming or installing refused, "-" (tast_why).
    pub why: Cell<CText>,
    /// Why the tick's check stopped, "-" (tast_check_why).
    pub check_why: Cell<CText>,
    /// The trampoline's page near the site (tast_page; a test may set its own).
    pub page: Cell<Address>,
    /// Our call at the site (tast_patched).
    pub patched: Cell<[u8; SITE_BYTES]>,
    /// Calls of the rule (tast_calls).
    pub calls: AtomicI64,
    /// Answers per slot (tast_answered).
    pub answered: [AtomicI64; SLOTS + 1],
    /// Answers that changed X4's (tast_changed).
    pub changed: AtomicI64,
    /// Answers of no target (tast_none).
    pub none: AtomicI64,
    /// X4's soft-target getter and registry find (tast_fn; set by the pins, or a test).
    pub functions: Cell<Functions>,
    /// A test's lookup in place of the map and X4's find (tast_find_test).
    pub find_test: Cell<Option<extern "C" fn(u64) -> Opaque>>,
}

/// A zero counter (a static's initial value).
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicI64 = AtomicI64::new(0);

/// The one state.
pub static STATE: State = State {
    armed: Cell::new(0),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    page: Cell::new(Address::NULL),
    patched: Cell::new([0; SITE_BYTES]),
    calls: ZERO,
    answered: [ZERO; SLOTS + 1],
    changed: ZERO,
    none: ZERO,
    functions: Cell::new(Functions::NONE),
    find_test: Cell::new(None),
};

/// C's InterlockedIncrement64 on a counter (the new value unused).
pub fn count(counter: &AtomicI64) {
    counter.fetch_add(1, x4::Ordering::SeqCst);
}
