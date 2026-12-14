//! What faction present keeps: the exchange's scope (frame thread), the three entries' patches (UI thread at
//! arming and restore), counters (interlocked) and the C tests' stand-ins. fpres_open, fpres_canonical,
//! fpres_sim_slot and fpres_sim_saved are pilot_present's (imports).
use x4::{Address, AtomicI64, CText, Cell, Flag};

use super::c_api::{AnchorFn, CastFn, InfoFn, KnownFn, OwnerFn, SetKnownFn, SlotFactionFn};
use super::types::JUMP_BYTES;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The "known to" entry's jump as written.
    pub known_patched: Cell<[u8; JUMP_BYTES]>,
    /// The "known to" entry is ours.
    pub known_installed: Flag,
    /// Answers of "known to" that the player faction's knowledge made yes (interlocked).
    pub known_shared: AtomicI64,
    /// A C test's "known to", None: X4's through the trampoline.
    pub known_test: Cell<Option<KnownFn>>,
    /// The "info unlocked" entry's jump as written.
    pub info_patched: Cell<[u8; JUMP_BYTES]>,
    /// The "info unlocked" entry is ours.
    pub info_installed: Flag,
    /// Own property's info answered unlocked (interlocked).
    pub info_own: AtomicI64,
    /// A C test's "info unlocked", None: X4's through the trampoline.
    pub info_test: Cell<Option<InfoFn>>,
    /// A C test's owner of a component, None: ui_trade's.
    pub owner_test: Cell<Option<OwnerFn>>,
    /// The character lookup's jump as written.
    pub cast_patched: Cell<[u8; JUMP_BYTES]>,
    /// The character lookup's entry is ours.
    pub cast_installed: Flag,
    /// Lookups asked for the player faction in a player faction's place (interlocked).
    pub cast_player: AtomicI64,
    /// A C test's character lookup, None: X4's through the trampoline.
    pub cast_test: Cell<Option<CastFn>>,
    /// Armed by gate.faction_present(1) (UI thread).
    pub armed: Flag,
    /// While a scope holds the exchange: the slot's own faction (frame thread).
    pub own: Cell<Address>,
    /// While a scope holds the exchange: the tree's anchor.
    pub anchor_open: Cell<Address>,
    /// While a scope holds the exchange: the cell of g_PlayerFaction.
    pub cell_open: Cell<Address>,
    /// The last refusal, "-" none (the status row).
    pub why: Cell<CText>,
    /// Exchanges made (interlocked).
    pub swaps: AtomicI64,
    /// Scope entries refused (interlocked).
    pub refused: AtomicI64,
    /// Scope exits that found g_PlayerFaction changed inside (interlocked).
    pub changed: AtomicI64,
    /// Scope exits that found the tree broken after the exchange back (interlocked).
    pub broken: AtomicI64,
    /// Build scopes opened (interlocked).
    pub sim_scopes: AtomicI64,
    /// The slot of the last exchange.
    pub slot_last: Cell<u32>,
    /// A C test's tree anchor, None: X4's faction table.
    pub anchor_test: Cell<Option<AnchorFn>>,
    /// A C test's faction of a slot, None: ui_trade's.
    pub slot_faction_test: Cell<Option<SlotFactionFn>>,
    /// Spaces made known to a player's own faction (interlocked).
    pub discovered: AtomicI64,
    /// native_gate_faction_discover (gate.faction_discover; UI thread).
    pub discover_on: Flag,
    /// A C test's SetKnown, None: X4's (the space's vtable).
    pub set_known_test: Cell<Option<SetKnownFn>>,
}

/// The one state.
pub static STATE: State = State {
    known_patched: Cell::new([0; JUMP_BYTES]),
    known_installed: Flag::new(false),
    known_shared: AtomicI64::new(0),
    known_test: Cell::new(None),
    info_patched: Cell::new([0; JUMP_BYTES]),
    info_installed: Flag::new(false),
    info_own: AtomicI64::new(0),
    info_test: Cell::new(None),
    owner_test: Cell::new(None),
    cast_patched: Cell::new([0; JUMP_BYTES]),
    cast_installed: Flag::new(false),
    cast_player: AtomicI64::new(0),
    cast_test: Cell::new(None),
    armed: Flag::new(false),
    own: Cell::new(Address::NULL),
    anchor_open: Cell::new(Address::NULL),
    cell_open: Cell::new(Address::NULL),
    why: Cell::new(CText::of(c"-")),
    swaps: AtomicI64::new(0),
    refused: AtomicI64::new(0),
    changed: AtomicI64::new(0),
    broken: AtomicI64::new(0),
    sim_scopes: AtomicI64::new(0),
    slot_last: Cell::new(0),
    anchor_test: Cell::new(None),
    slot_faction_test: Cell::new(None),
    discovered: AtomicI64::new(0),
    discover_on: Flag::new(false),
    set_known_test: Cell::new(None),
};
