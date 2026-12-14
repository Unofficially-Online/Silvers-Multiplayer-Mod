//! Present RNG's constants and records (C: determinism/random/present_rng/types.h and present_rng.h).
use x4::Cell;

/// The key domain of effect words and the combat counter: "X4LPRESE" (C's PRNG_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c50_5245_5345;
/// The hooked entries (C's PRNG_ENTRIES).
pub const ENTRIES: usize = 2;
/// Rows of the ring (C's PRNG_ROWS).
pub const ROWS: usize = 8_192;
/// (site, owner) pairs one tick keeps ordinals for (C's PRNG_EFFECT_KEYS).
pub const EFFECT_KEYS: usize = 1_024;
/// The ordinal's high bit when the pair table is full (ours).
pub const OVERFLOW_ORDINAL: u32 = 1 << 31;
/// The page offset of SpawnEffect's trampoline (the entry's first bytes, then a jump back; c_kept.h).
pub const EFFECT_TRAMPOLINE: usize = 64;
/// The page offset of the combat check's trampoline (c_kept.h).
pub const COMBAT_TRAMPOLINE: usize = 128;
/// The lowest value an effect's owner argument may have to be read as a pointer (ours: the null page range).
pub const OWNER_LOWEST: u64 = 65_536;
/// One past the highest user-space address (ours: x64's 47-bit user space).
pub const OWNER_END: u64 = 1 << 47;
/// Steps not known (C's UINT32_MAX from actor_all_steps).
pub const UNKNOWN_STEPS: u32 = u32::MAX;

/// The entries' indices: the counters' first index and the swap mode's bit.
pub mod which {
    /// SpawnEffect (swap bit 1).
    pub const EFFECT: usize = 0;
    /// The player's combat-music check (swap bit 2).
    pub const COMBAT: usize = 1;
}

/// SpawnEffect's prototype (C's prng_effect_fn).
pub type EffectFn = extern "C" fn(
    x4::c::Opaque,
    x4::c::Opaque,
    x4::c::Opaque,
    x4::c::Opaque,
    u64,
    u64,
    u64,
    u64,
    u64,
    u64,
) -> u64;
/// The combat check's prototype (C's prng_combat_fn).
pub type CombatFn = extern "C" fn(x4::c::Opaque);

/// SpawnEffect's ten arguments, as X4 passed them.
#[derive(Clone, Copy)]
pub struct EffectArgs {
    /// Arguments 1 to 4 (pointers).
    pub pointers: [x4::c::Opaque; 4],
    /// Arguments 5 to 10; the eighth argument (index 3) is the owner.
    pub words: [u64; 6],
}

impl EffectArgs {
    /// X4's call of `original` with these arguments.
    pub fn call(&self, original: EffectFn) -> u64 {
        let [a1, a2, a3, a4] = self.pointers;
        let [a5, a6, a7, a8, a9, a10] = self.words;
        original(a1, a2, a3, a4, a5, a6, a7, a8, a9, a10)
    }

    /// The eighth argument: the owner's object.
    pub fn owner(&self) -> u64 {
        self.words[3]
    }
}

/// One (site, owner) pair of the tick and its calls (C's prng_effect_keys element).
#[repr(C)]
pub struct EffectKey {
    /// The call's site (image offset of its return address).
    pub site: Cell<u32>,
    /// The owner's portable key.
    pub owner: Cell<u64>,
    /// The pair's calls so far in the tick.
    pub count: Cell<u32>,
}
x4::cell_struct!(EffectKey { site, owner, count });

impl EffectKey {
    /// An empty pair.
    pub const fn new() -> Self {
        Self { site: Cell::new(0), owner: Cell::new(0), count: Cell::new(0) }
    }
}

/// One row of the ring (C's prng_row_t).
#[repr(C)]
pub struct EffectRow {
    /// The tick.
    pub tick: Cell<u64>,
    /// The owner's portable key.
    pub owner: Cell<u64>,
    /// The first shared runtime ID the call took.
    pub first_shared: Cell<u64>,
    /// The call's site.
    pub site: Cell<u32>,
    /// The call's ordinal.
    pub ordinal: Cell<u32>,
    /// Shared runtime IDs taken.
    pub shared: Cell<u32>,
    /// Local runtime IDs taken.
    pub local: Cell<u32>,
    /// 0: took runtime IDs; 1: traced.
    pub kind: Cell<u32>,
    /// The view scope the call ran in.
    pub scope: Cell<u32>,
    /// 1 when the call's word was swapped.
    pub swapped: Cell<u32>,
    /// The low half of the word the call found.
    pub found: Cell<u32>,
    /// The call's draws.
    pub draws: Cell<u32>,
}
x4::cell_struct!(EffectRow {
    tick,
    owner,
    first_shared,
    site,
    ordinal,
    shared,
    local,
    kind,
    scope,
    swapped,
    found,
    draws
});

impl EffectRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            owner: Cell::new(0),
            first_shared: Cell::new(0),
            site: Cell::new(0),
            ordinal: Cell::new(0),
            shared: Cell::new(0),
            local: Cell::new(0),
            kind: Cell::new(0),
            scope: Cell::new(0),
            swapped: Cell::new(0),
            found: Cell::new(0),
            draws: Cell::new(0),
        }
    }
}

/// The values of one row, written into the ring in C's field order.
pub struct RowValues {
    /// The tick.
    pub tick: u64,
    /// The owner's portable key.
    pub owner: u64,
    /// The first shared runtime ID.
    pub first_shared: u64,
    /// The site.
    pub site: u32,
    /// The ordinal.
    pub ordinal: u32,
    /// Shared IDs taken.
    pub shared: u32,
    /// Local IDs taken.
    pub local: u32,
    /// The kind.
    pub kind: u32,
    /// The scope.
    pub scope: u32,
    /// 1 when swapped.
    pub swapped: u32,
    /// The low half of the found word.
    pub found: u32,
    /// The draws.
    pub draws: u32,
}

/// The runtime IDs taken inside the current effect call (C's prng_effect_ids_t).
#[repr(C)]
pub struct EffectIds {
    /// Effect calls open on the simulation thread.
    pub depth: Cell<i32>,
    /// Shared IDs taken in the innermost open call.
    pub shared: Cell<u32>,
    /// Local IDs taken in the innermost open call.
    pub local: Cell<u32>,
    /// The first shared ID it took.
    pub first: Cell<u64>,
}
x4::cell_struct!(EffectIds { depth, shared, local, first });

impl EffectIds {
    /// None open.
    pub const fn new() -> Self {
        Self { depth: Cell::new(0), shared: Cell::new(0), local: Cell::new(0), first: Cell::new(0) }
    }
}
