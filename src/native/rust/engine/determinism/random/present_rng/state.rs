//! What present RNG keeps. Arming, the check and the uninstall (kept C): the UI and gate threads; the handlers'
//! counters, the effect keys and the ID counts: the simulation thread; the ring index: interlocked.
use x4::{Address, AtomicI64, CText, Cell};

use super::c_api::{CombatTest, EffectTest, ScopeTest, UnpickedTest, WordTest};
use super::types::{EFFECT_KEYS, ENTRIES, EffectIds, EffectKey, EffectRow, ROWS};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 from arming until the uninstall gave both entries back.
    pub installed: Cell<i32>,
    /// Bit per entry patched.
    pub on: Cell<u32>,
    /// Bit per entry whose calls swap the word (3 both, 1 effect, 2 combat, 0 hooks only).
    pub swap: Cell<u32>,
    /// The near page with the stubs and trampolines (kept C allocates and writes it).
    pub page: Cell<Address>,
    /// The five bytes each entry was patched with.
    pub patched: Cell<[[u8; 5]; ENTRIES]>,
    /// Why the last arming refused ("-": none).
    pub why: Cell<CText>,
    /// Why the last check failed ("-": none).
    pub check_why: Cell<CText>,
    /// Calls that unwound (stop 251).
    pub failures: AtomicI64,
    /// Calls off the simulation thread.
    pub foreign: AtomicI64,
    /// Calls per entry that swapped.
    pub calls: Cell<[u64; ENTRIES]>,
    /// Swapped calls per entry that drew.
    pub drew: Cell<[u64; ENTRIES]>,
    /// Their draws per entry.
    pub draws: Cell<[u64; ENTRIES]>,
    /// The combat check's private counter.
    pub counter: Cell<u64>,
    /// Tests: the thread's word.
    pub word_test: Cell<Option<WordTest>>,
    /// The (site, owner) pairs of the effect tick.
    pub effect_keys: [EffectKey; EFFECT_KEYS],
    /// How many pairs are set.
    pub effect_key_count: Cell<u32>,
    /// The tick the pairs belong to (u64::MAX: none yet).
    pub effect_tick: Cell<u64>,
    /// Calls the full pair table had no room for.
    pub effect_overflow: Cell<u64>,
    /// Tests: the view scope (C's view_ui_scope otherwise).
    pub scope_test: Cell<Option<ScopeTest>>,
    /// The row ring.
    pub rows_ring: [EffectRow; ROWS],
    /// Rows written (the next row's index).
    pub rows: AtomicI64,
    /// The first tick of the trace window.
    pub trace_first: Cell<u64>,
    /// The last tick of the trace window.
    pub trace_last: Cell<u64>,
    /// Shared runtime IDs effect calls took.
    pub ids_shared: Cell<u64>,
    /// Local runtime IDs effect calls took.
    pub ids_local: Cell<u64>,
    /// The IDs of the open effect call.
    pub effect_ids: EffectIds,
    /// Tests: SpawnEffect's original.
    pub effect_original_test: Cell<Option<EffectTest>>,
    /// Tests: the combat check's original.
    pub combat_original_test: Cell<Option<CombatTest>>,
    /// Combat checks left out: no pick yet in music mode 4 or 5.
    pub unpicked: AtomicI64,
    /// Tests: the unpicked check.
    pub unpicked_test: Cell<Option<UnpickedTest>>,
}

/// The one state.
pub static STATE: State = State {
    installed: Cell::new(0),
    on: Cell::new(0),
    swap: Cell::new(3),
    page: Cell::new(Address::new(0)),
    patched: Cell::new([[0; 5]; ENTRIES]),
    why: Cell::new(CText::of(c"-")),
    check_why: Cell::new(CText::of(c"-")),
    failures: AtomicI64::new(0),
    foreign: AtomicI64::new(0),
    calls: Cell::new([0; ENTRIES]),
    drew: Cell::new([0; ENTRIES]),
    draws: Cell::new([0; ENTRIES]),
    counter: Cell::new(0),
    word_test: Cell::new(None),
    effect_keys: [const { EffectKey::new() }; EFFECT_KEYS],
    effect_key_count: Cell::new(0),
    effect_tick: Cell::new(u64::MAX),
    effect_overflow: Cell::new(0),
    scope_test: Cell::new(None),
    rows_ring: [const { EffectRow::new() }; ROWS],
    rows: AtomicI64::new(0),
    trace_first: Cell::new(1),
    trace_last: Cell::new(0),
    ids_shared: Cell::new(0),
    ids_local: Cell::new(0),
    effect_ids: EffectIds::new(),
    effect_original_test: Cell::new(None),
    combat_original_test: Cell::new(None),
    unpicked: AtomicI64::new(0),
    unpicked_test: Cell::new(None),
};
