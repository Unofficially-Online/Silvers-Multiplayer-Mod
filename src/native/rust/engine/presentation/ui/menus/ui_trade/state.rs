//! What the UI trade family keeps: the pins' answer, the hooks and their page, the test seams for X4's owner and
//! accounts, the faction scope, the status row's counters. Arming and the scope run on the UI thread, the pass and
//! the restore on the frame thread; X4 calls the wrappers on whichever thread runs the export.
use x4::c::Opaque;
use x4::{Address, AtomicI64, CText, Cell};

use super::c_api::{AccountOf, NewAccount, OwnerOf};
use super::types::{ARGS, ENTRY_BYTES, HOOKS, STRING_MAX};

/// The status row's counters (interlocked: X4's threads call the wrappers).
pub struct Counters {
    /// Calls of this client's UI captured as events (uitrade_captured).
    pub captured: AtomicI64,
    /// Calls left to X4: simulation, the probe, an apply (uitrade_passed).
    pub passed: AtomicI64,
    /// Calls refused at the capture: an unmapped subject, a string too long (uitrade_refused).
    pub refused: AtomicI64,
    /// Events run at the apply (uitrade_runs).
    pub runs: AtomicI64,
    /// Events that ran nothing, the same everywhere: subject gone, no faction (uitrade_skipped).
    pub skipped: AtomicI64,
    /// Faction scopes opened (uitrade_scopes).
    pub scopes: AtomicI64,
    /// Scopes not needed: the slot's faction is the player faction (uitrade_scope_same).
    pub scope_same: AtomicI64,
    /// Scopes refused (uitrade_scope_refused).
    pub scope_refused: AtomicI64,
}

/// The faction scope: g_PlayerFaction set to a slot's faction around one call (the frame thread, inside an
/// apply only).
pub struct Scope {
    /// A scope is open (uitrade_scope_open; the faction, research and player settings modules read it).
    pub open: Cell<i32>,
    /// g_PlayerFaction before the scope (uitrade_scope_saved; neighbours read it).
    pub saved: Cell<Opaque>,
    /// The faction the scope set (uitrade_scope_faction).
    pub faction: Cell<Opaque>,
    /// The slot whose faction the scope set (uitrade_scope_slot).
    pub slot: Cell<u32>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The pins: 0 unchecked, 1 as pinned, -1 not (uitrade_pins_checked).
    pub pins_checked: Cell<i32>,
    /// The entries hold our jumps (uitrade_installed).
    pub installed: Cell<i32>,
    /// Every entry is X4's again (uitrade_restored).
    pub restored: Cell<i32>,
    /// The stage (uitrade_stage).
    pub stage: Cell<CText>,
    /// The first failure's reason (uitrade_why_text; the UI replay reads it).
    pub why: Cell<CText>,
    /// The hooks' near page from the UI replay's search, null none (uitrade_page).
    pub page: Cell<Address>,
    /// Each entry's first bytes as ours: the jump to its stride's wrapper jump (uitrade_patched).
    pub patched: Cell<[[u8; ENTRY_BYTES]; HOOKS as usize]>,
    /// Each export's trampoline: X4's own function (uitrade_tramp; tests set stand-ins).
    pub trampolines: Cell<[Opaque; HOOKS as usize]>,
    /// Tests: X4's owner of an object (uitrade_owner_fn).
    pub owner_of: Cell<OwnerOf>,
    /// Tests: X4's account a handle resolves to (uitrade_account_fn).
    pub account_of: Cell<AccountOf>,
    /// Tests: a constructed account (uitrade_new_account_fn).
    pub new_account: Cell<NewAccount>,
    /// Accounts made for pool factions (uitrade_accounts_made; the frame thread, in the probe's frame).
    pub accounts_made: Cell<i64>,
    /// The strings of the event being run, NUL-terminated: X4's function gets pointers to them (uitrade_run's
    /// static strings).
    pub run_strings: Cell<[[u8; STRING_MAX + 1]; ARGS]>,
    /// The faction scope.
    pub scope: Scope,
    /// The status row's counters.
    pub counters: Counters,
}

/// A counter's start value.
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicI64 = AtomicI64::new(0);

/// The one state.
pub static STATE: State = State {
    pins_checked: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(1),
    stage: Cell::new(CText::of(c"off")),
    why: Cell::new(CText::of(c"-")),
    page: Cell::new(Address::new(0)),
    patched: Cell::new([[0; ENTRY_BYTES]; HOOKS as usize]),
    trampolines: Cell::new([Opaque::NULL; HOOKS as usize]),
    owner_of: Cell::new(None),
    account_of: Cell::new(None),
    new_account: Cell::new(None),
    accounts_made: Cell::new(0),
    run_strings: Cell::new([[0; STRING_MAX + 1]; ARGS]),
    scope: Scope {
        open: Cell::new(0),
        saved: Cell::new(Opaque::NULL),
        faction: Cell::new(Opaque::NULL),
        slot: Cell::new(0),
    },
    counters: Counters {
        captured: ZERO,
        passed: ZERO,
        refused: ZERO,
        runs: ZERO,
        skipped: ZERO,
        scopes: ZERO,
        scope_same: ZERO,
        scope_refused: ZERO,
    },
};
