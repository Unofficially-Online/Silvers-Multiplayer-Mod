//! Spawn RNG's constants and records (C: determinism/random/spawn_rng/types.h).
use x4::Address;

/// The thunk slot Generate's entry jumps to (C's SPAWN_RNG_THUNK).
pub const THUNK_SLOT: u32 = 3072;
/// The opcode of `jmp rel32` written over Generate's entry.
pub const JMP_REL32: u8 = 0xe9;
/// The key's seed domain, the ASCII text "X4LSPWN1" (C's SPAWN_RNG_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c53_5057_4e31;
/// Rows kept (C's SPAWN_RNG_RING).
pub const RING: usize = 1024;
/// Mode 'observe': the same keys and rows, no write (C's SPAWN_RNG_OBSERVE).
pub const OBSERVE: i32 = 0;
/// Mode 'key': the thread's word set from the explicit state (C's SPAWN_RNG_KEY).
pub const KEY: i32 = 1;
/// The admitted boot phase (C's `boot_phase < 3` counts boot calls).
pub const PHASE_ADMITTED: i32 = 3;
/// script_rng_steps' answer when the steps are not known (C's UINT32_MAX).
pub const UNKNOWN_DRAWS: u32 = u32::MAX;

/// One Generate call's scope, a local of the C wrapper (C's spawn_rng_scope).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Scope {
    /// The thread's random word (C's `uint64_t *`).
    pub word: Address,
    /// The caller's word before the call.
    pub saved: u64,
    /// The explicit generator state's word.
    pub state: u64,
    /// The key derived from it.
    pub key: u64,
    /// The thread's word at the entry (the key in 'key' mode).
    pub entry: u64,
    /// The gate's tick.
    pub tick: u64,
    /// The boot phase.
    pub phase: u32,
    /// 1 on the UI thread.
    pub ui: u32,
    /// 1 while the scope is open.
    pub active: u32,
    /// C's padding before `site`.
    pub pad: u32,
    /// Generate's return RVA (the wrapper writes it).
    pub site: u64,
    /// The image frames above the site (the wrapper writes them).
    pub chain: [u32; 4],
    /// The explicit state's address.
    pub at: usize,
}
x4::plain_struct!(Scope { word, saved, state, key, entry, tick, phase, ui, active, pad, site, chain, at });

impl Scope {
    /// C's memset(s, 0, sizeof *s).
    pub const ZERO: Self = Self {
        word: Address::NULL,
        saved: 0,
        state: 0,
        key: 0,
        entry: 0,
        tick: 0,
        phase: 0,
        ui: 0,
        active: 0,
        pad: 0,
        site: 0,
        chain: [0; 4],
        at: 0,
    };
}

/// One closed scope in the ring (C's spawn_rng_row_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct CallRow {
    /// The gate's tick.
    pub tick: u64,
    /// The explicit state's word.
    pub state: u64,
    /// Its key.
    pub key: u64,
    /// The caller's word before the call.
    pub caller: u64,
    /// The thread's word at the entry.
    pub entry: u64,
    /// The thread's word at the exit.
    pub exit: u64,
    /// Generator steps from entry to exit (UNKNOWN_DRAWS when not known).
    pub draws: u32,
    /// The boot phase.
    pub phase: u32,
    /// 1 on the UI thread.
    pub ui: u32,
    /// 1 when Generate returned, 0 when it unwound.
    pub normal: u32,
    /// The mode.
    pub mode: u32,
    /// C's padding before `site`.
    pub pad: u32,
    /// Generate's return RVA.
    pub site: u64,
    /// The image frames above the site.
    pub chain: [u32; 4],
    /// The explicit state's address.
    pub at: usize,
}
x4::plain_struct!(CallRow {
    tick,
    state,
    key,
    caller,
    entry,
    exit,
    draws,
    phase,
    ui,
    normal,
    mode,
    pad,
    site,
    chain,
    at
});

impl CallRow {
    /// An empty row.
    pub const ZERO: Self = Self {
        tick: 0,
        state: 0,
        key: 0,
        caller: 0,
        entry: 0,
        exit: 0,
        draws: 0,
        phase: 0,
        ui: 0,
        normal: 0,
        mode: 0,
        pad: 0,
        site: 0,
        chain: [0; 4],
        at: 0,
    };
}
