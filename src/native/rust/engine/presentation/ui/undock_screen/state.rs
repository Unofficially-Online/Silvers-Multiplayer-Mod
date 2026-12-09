//! What the undock screen keeps: the entry's jump, the hooks' state, the tests' stand-ins, X4's game-plan handlers
//! and the counters. Arming and the restore run on the UI thread; X4 calls the raise and the handlers on the UI
//! thread; the counters are interlocked.
use x4::{AtomicI64, CText, Cell};

use super::c_api::{PlanHandler, Raise, ScopeSlot};
use super::types::{HEAD, PLANS, SITES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The raise's first bytes as ours: the jump to the stub (udscr_patched).
    pub patched: Cell<[u8; HEAD]>,
    /// The raise's entry holds our jump (udscr_installed).
    pub installed: Cell<i32>,
    /// Why arming refused, "-" none (udscr_why).
    pub why: Cell<CText>,
    /// Events passed to this client's UI per site (udscr_shown).
    pub shown: [AtomicI64; SITES],
    /// Events held per site (udscr_held).
    pub held: [AtomicI64; SITES],
    /// Tests: X4's raise (udscr_original_test).
    pub original_test: Cell<Raise>,
    /// Tests: the slot whose scope is open (udscr_scope_test).
    pub scope_test: Cell<ScopeSlot>,
    /// Our three game-plan handlers are in the vtable (udscr_plan_installed).
    pub plan_installed: Cell<i32>,
    /// Game-plan calls passed to X4 (udscr_plan_shown).
    pub plan_shown: AtomicI64,
    /// Game-plan calls held (udscr_plan_held).
    pub plan_held: AtomicI64,
    /// X4's three handlers (udscr_plan_original; tests set their own).
    pub plan_original: Cell<[PlanHandler; PLANS]>,
}

/// A counter's start value.
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicI64 = AtomicI64::new(0);

/// The one state.
pub static STATE: State = State {
    patched: Cell::new([0; HEAD]),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    shown: [ZERO; SITES],
    held: [ZERO; SITES],
    original_test: Cell::new(None),
    scope_test: Cell::new(None),
    plan_installed: Cell::new(0),
    plan_shown: ZERO,
    plan_held: ZERO,
    plan_original: Cell::new([None; PLANS]),
};
