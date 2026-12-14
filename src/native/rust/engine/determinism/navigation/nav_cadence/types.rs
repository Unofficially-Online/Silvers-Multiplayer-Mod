//! Nav cadence's limits, modes and records (C: determinism/navigation/nav_cadence/types.h).
use x4::Cell;

/// The branch sites rewritten in X4's navigation update (C's NAV_CADENCE_SITES).
pub const SITES: usize = 4;
/// Slots of each insert-only ID table (C's NAV_PROBE_TABLE).
pub const PROBE_TABLE: usize = 65536;
/// IDs one table holds at most: three quarters of its slots.
pub const TABLE_FILL: u32 = (PROBE_TABLE / 4 * 3) as u32;
/// The creation tick's shift in a created ID (C's NAV_CREATED_TICK_SHIFT; world_created.h).
pub const CREATED_TICK_SHIFT: u32 = 40;
/// The creation tick's mask after the shift (C's NAV_CREATED_TICK_LIMIT).
pub const CREATED_TICK_LIMIT: u64 = 0x7f_ffff;
/// Rows the state ring keeps (C's NAV_CADENCE_RING).
pub const RING: usize = 4096;
/// Watched ships at most (C's NAV_CADENCE_WATCH: the world-hash watch list plus native_gate_nav_cadence_watch).
pub const WATCH: usize = 128;
/// The per-slot arrays' length (C's ACTOR_CAPACITY, registry's; compared with C at start).
pub const ACTOR_CAPACITY: usize = 30;
/// The table hash's multiplier (the golden ratio's 64 bits).
pub const TABLE_HASH: u64 = 0x9e37_79b9_7f4a_7c15;
/// The table hash keeps the product's top 16 bits.
pub const TABLE_HASH_SHIFT: u32 = 48;
/// Bytes of the largest pinned block copied for its hash (C's `copy[0x150]`).
pub const PIN_COPY: usize = 0x150;
/// Bytes of one CAS block of X4's code.
pub const BLOCK: u32 = 16;
/// Parents walked from a ship to its zone at most.
pub const ZONE_DEPTH: u32 = 16;
/// A flight behaviour that is unreadable or outside the image.
pub const BEHAVIOUR_UNREADABLE: u32 = 0xffff_ffff;
/// Avoidance flags that could not be read.
pub const AVOID_UNREADABLE: u8 = 0xff;
/// A scene role (body or zone scene) that could not be read.
pub const ROLE_UNREADABLE: u8 = 3;
/// The upkeep refreshes faster than this many seconds count as mid, slower as slow.
pub const MID_LIMIT_S: f64 = 1.0;

/// The modes (C's NAV_CADENCE_OFF / _FAR / _EVERY / _OBSERVE).
pub mod mode {
    /// Not armed.
    pub const OFF: i32 = 0;
    /// Every ship gets X4's far-from-camera interval (the default).
    pub const FAR: i32 = 1;
    /// Every ship refreshes every frame.
    pub const EVERY: i32 = 2;
    /// Counted, nothing written.
    pub const OBSERVE: i32 = 3;
}

/// One branch site (C's nav_cadence_site_t): its RVA and its little-endian 2-byte values.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SiteRow {
    /// The 9.00 RVA of the branch.
    pub rva: u32,
    /// X4's branch.
    pub original: u16,
    /// The 'far' branch.
    pub distant: u16,
    /// The 'every' branch (= original when untouched).
    pub every: u16,
    /// C's tail padding.
    pub pad: u16,
}

/// Counts of one group (C's nav_cadence_counts): calls, then per block (params, probes) refreshed, now, mid
/// (0.5-1 s) and slow (1-2 s).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Counts {
    /// Upkeep calls.
    pub calls: u64,
    /// Refreshes per block.
    pub refresh: [u64; 2],
    /// Refreshes due at once per block.
    pub now: [u64; 2],
    /// Refreshes due within a second per block.
    pub mid: [u64; 2],
    /// Refreshes due later per block.
    pub slow: [u64; 2],
}

impl Counts {
    /// All zero (C's memset).
    pub const ZERO: Counts = Counts { calls: 0, refresh: [0; 2], now: [0; 2], mid: [0; 2], slow: [0; 2] };
}

/// One upkeep call's sample, the caller's (C's nav_cadence_sample in nav/types.h): written by enter, read by leave.
#[repr(C)]
pub struct SampleCells {
    /// The frame's time the call ran at.
    pub time: Cell<f64>,
    /// The parameter refresh deadline.
    pub params: Cell<f64>,
    /// The obstacle-probe deadline.
    pub probe: Cell<f64>,
    /// The parameter refresh is on.
    pub params_on: Cell<u8>,
    /// The probe is on.
    pub probe_on: Cell<u8>,
    /// 1 when the sample was read.
    pub valid: Cell<u32>,
}

x4::cell_struct!(SampleCells { time, params, probe, params_on, probe_on, valid });

impl SampleCells {
    /// A zeroed sample (for leave's own reading; C's local).
    pub const fn new() -> Self {
        Self {
            time: Cell::new(0.0),
            params: Cell::new(0.0),
            probe: Cell::new(0.0),
            params_on: Cell::new(0),
            probe_on: Cell::new(0),
            valid: Cell::new(0),
        }
    }
}

/// A ship's refresh state after an upkeep call (C's nav_cadence_state; nav_player.h keeps its own).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ShipState {
    /// The gate tick.
    pub tick: u64,
    /// The parameter refresh deadline.
    pub params: f64,
    /// The obstacle-probe deadline.
    pub probe: f64,
    /// The ship's attention (-1 unreadable).
    pub attention: i32,
    /// The Agent's flight behaviour's vtable RVA (0 none, BEHAVIOUR_UNREADABLE).
    pub behaviour: u32,
    /// The parameter refresh is on.
    pub params_on: u8,
    /// The probe is on.
    pub probe_on: u8,
    /// The controller has a probe block.
    pub probe_present: u8,
    /// The main body's scene role (0 none, 1 Main, 2 another, 3 unreadable).
    pub body: u8,
    /// The zone's scene role (as body).
    pub zone_scene: u8,
    /// The avoidance flags (bit 0 +0xf5c, bit 1 +0xf5d; AVOID_UNREADABLE).
    pub avoid: u8,
    /// C's tail padding, zero as C's memset leaves it.
    pub pad: [u8; 2],
}

impl ShipState {
    /// All zero (C's memset).
    pub const ZERO: ShipState = ShipState {
        tick: 0,
        params: 0.0,
        probe: 0.0,
        attention: 0,
        behaviour: 0,
        params_on: 0,
        probe_on: 0,
        probe_present: 0,
        body: 0,
        zone_scene: 0,
        avoid: 0,
        pad: [0; 2],
    };
}

/// One NAV_CADENCE_ROW (C's nav_cadence_ring_t): a fixture actor (saved 0) or a watched ship (actor 0).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct RingRow {
    /// The fixture actor (1-based), 0 for a watched ship.
    pub actor: u32,
    /// The watched ship's saved ID, 0 for a fixture actor.
    pub saved: u64,
    /// The state.
    pub state: ShipState,
}

impl RingRow {
    /// An empty row (C's zeroed static).
    pub const ZERO: RingRow = RingRow { actor: 0, saved: 0, state: ShipState::ZERO };
}

/// The portable key kinds of world_identity (C's WORLD_KEY_*; compared with C at start).
pub mod world_key {
    /// A saved ID.
    pub const SAVED: u32 = 0;
    /// A created ID.
    pub const CREATED: u32 = 1;
    /// No portable key.
    pub const NONE: u32 = 2;
}
