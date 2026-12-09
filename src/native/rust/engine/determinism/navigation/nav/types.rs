//! Navigation upkeep's constants, X4's update signature and the records (C: determinism/navigation/nav/types.h).
use x4::Cell;
use x4::c::Opaque;

/// The per-slot arrays' length (C's ACTOR_CAPACITY, registry's; compared with C at start).
pub const ACTOR_CAPACITY: usize = 30;
/// The seed domain of a fixture ship's update ("NAV_UPDT").
pub const DOMAIN: u64 = 0x4e41_565f_5550_4454;
/// X4's navigation upkeep: (controller, game time) (C's nav_fn).
pub type NavFn = extern "C" fn(Opaque, f64);

/// The refresh cadence counters nav_cadence fills around one call (C's nav_cadence_sample, on the caller's stack).
#[repr(C)]
#[derive(Clone, Copy, Default, Debug)]
pub struct CadenceSample {
    /// The call's game time.
    pub time: f64,
    /// The params deadline seen.
    pub params: f64,
    /// The probe deadline seen.
    pub probe: f64,
    /// The params refresh was on.
    pub params_on: u8,
    /// The probe was on.
    pub probe_on: u8,
    /// C's padding (zero here; indeterminate on C's stack, never read).
    pub pad_after_probe_on: [u8; 2],
    /// 1 when nav_cadence filled the record.
    pub valid: u32,
}

/// One fixture ship's last update (C's nav_sample): written by the UI thread in the frame, read by the NAV row,
/// the snapshot and the registry.
#[repr(C)]
pub struct SampleCells {
    /// The tick of the calls counted.
    pub tick: Cell<u64>,
    /// Calls in that tick.
    pub calls: Cell<u64>,
    /// The last call's game time, its bits.
    pub time: Cell<u64>,
    /// The params deadline before X4's update, its bits.
    pub deadline_before: Cell<u64>,
    /// The params deadline after X4's update, its bits.
    pub deadline_after: Cell<u64>,
    /// The thread's word as X4's update began (0 without a word).
    pub rng_before: Cell<u64>,
    /// The thread's word as X4's update returned (0 without a word).
    pub rng_after: Cell<u64>,
    /// 1 when this call made the first refresh due.
    pub initialized: Cell<u32>,
}

x4::cell_struct!(SampleCells {
    tick,
    calls,
    time,
    deadline_before,
    deadline_after,
    rng_before,
    rng_after,
    initialized
});

impl SampleCells {
    /// An empty sample (C's zeroed static).
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            calls: Cell::new(0),
            time: Cell::new(0),
            deadline_before: Cell::new(0),
            deadline_after: Cell::new(0),
            rng_before: Cell::new(0),
            rng_after: Cell::new(0),
            initialized: Cell::new(0),
        }
    }
}
