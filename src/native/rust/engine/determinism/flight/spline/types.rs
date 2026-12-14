//! The module's numbers, X4's update type and its records (C's spline/types.h).
use x4::c::Opaque;
use x4::{Address, Cell};

/// Fixture actor slots (the registry's ACTOR_CAPACITY; compared with C at start).
pub const ACTOR_SLOTS: usize = 30;
/// The u32 words of a flight control model a sample keeps (C's 0x4b0 / 4).
pub const MODEL_WORDS: usize = 0x4b0 / 4;
/// The u32 words of a slot, and of the Agent's flight parameters, a sample keeps (C's 0x1a0 / 4).
pub const SLOT_WORDS: usize = 0x1a0 / 4;
/// The bound of a fixture update's wait, in ms.
pub const FIXTURE_TIMEOUT_MS: u32 = 1000;
/// The bound of every other update's wait, in ms (C's SPLINE_JOIN_ALL_TIMEOUT).
pub const JOIN_ALL_TIMEOUT_MS: u32 = 2000;
/// The words of a pending request deque: {proxy, map, map size, offset, count} (C's `uint64_t queue[5]`).
pub const DEQUE_WORDS: usize = 5;
/// The largest map size a deque may have (a power of two).
pub const DEQUE_MAP_MAX: u64 = 4096;
/// A request's status once the calculator published it (0 before; anything above is unknown).
pub const PUBLISHED: u32 = 1;
/// The census reads the model's progress and its three speed scale factors (C's 16 bytes at +0xd0).
pub const PROGRESS_WORDS: usize = 4;
/// The sample's before [0] and after [1] halves.
pub const BEFORE: usize = 0;
/// The sample's after half.
pub const AFTER: usize = 1;

/// X4's spline model update (C's flight_fn): the model, its slot, dt, the game time, cheap, the player flag.
pub type FlightFn = extern "C" fn(Opaque, Opaque, f32, f64, u8, u8);

/// One fixture ship's last spline update (C's spline_sample): model, slot and flight parameters before [0]
/// and after [1], and its pending request. Raw bytes hold pointers: diagnostics, never portable hashes.
/// Written on the pathing thread of that ship, read by gate.spline on the UI thread.
#[repr(C)]
pub struct Sample {
    /// The tick of the last update.
    pub tick: Cell<u64>,
    /// Updates in that tick.
    pub calls: Cell<u64>,
    /// The update's game time (the double's bits).
    pub time: Cell<u64>,
    /// X4 asked a cheap update.
    pub cheap: Cell<u64>,
    /// The cheap flag X4's update got (0 while the refresh is on).
    pub applied_cheap: Cell<u64>,
    /// The player flag of the update.
    pub player: Cell<u64>,
    /// The update waited for its published route.
    pub waited: Cell<u64>,
    /// The update's dt (the float's bits).
    pub dt: Cell<u32>,
    /// The model before and after X4's update.
    pub model: Cell<[[u32; MODEL_WORDS]; 2]>,
    /// The slot before and after X4's update.
    pub slot: Cell<[[u32; SLOT_WORDS]; 2]>,
    /// The Agent's flight parameters before the update.
    pub params: Cell<[u32; SLOT_WORDS]>,
    /// The requests pending before and after.
    pub pending_count: Cell<[u64; 2]>,
    /// The front request's status before and after.
    pub pending_status: Cell<[u32; 2]>,
    /// The front request's flags before and after.
    pub pending_flags: Cell<[u32; 2]>,
}
x4::cell_struct!(Sample {
    tick,
    calls,
    time,
    cheap,
    applied_cheap,
    player,
    waited,
    dt,
    model,
    slot,
    params,
    pending_count,
    pending_status,
    pending_flags,
});

impl Sample {
    /// A sample before any update.
    pub const fn zero() -> Self {
        Self {
            tick: Cell::new(0),
            calls: Cell::new(0),
            time: Cell::new(0),
            cheap: Cell::new(0),
            applied_cheap: Cell::new(0),
            player: Cell::new(0),
            waited: Cell::new(0),
            dt: Cell::new(0),
            model: Cell::new([[0; MODEL_WORDS]; 2]),
            slot: Cell::new([[0; SLOT_WORDS]; 2]),
            params: Cell::new([0; SLOT_WORDS]),
            pending_count: Cell::new([0; 2]),
            pending_status: Cell::new([0; 2]),
            pending_flags: Cell::new([0; 2]),
        }
    }
}

/// The front of a model's pending request deque (C's spline_front_t): how many are pending, the front
/// request's status (0 pending, 1 published) and flags, and the request itself. The update consumes the front
/// request in the first update that finds it published.
// `front` is the motion watch's (C reads it); the Rust reads count, status and flags.
#[allow(dead_code)]
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Front {
    /// Requests pending.
    pub count: u64,
    /// The front request's status.
    pub status: u32,
    /// The front request's flags.
    pub flags: u32,
    /// The front request (NULL when none was read).
    pub front: Address,
}

/// The motion watch's request row of a watched ship's update (C's spline_watch_t): begin matches the model's
/// Agent, seen reads the front request the update will see (after any join), end reads what the update left.
// Filled and read by the motion watch's C; the Rust only sets `waited`.
#[allow(dead_code)]
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Watch {
    /// The watch slot.
    pub slot: u32,
    /// Requests pending at the start.
    pub count_in: u32,
    /// The front request's status.
    pub status: u32,
    /// The front request's flags.
    pub flags: u32,
    /// The route's points.
    pub points: u32,
    /// The route's result.
    pub result: u32,
    /// The request's ordinal.
    pub ordinal: u32,
    /// X4 asked a cheap update.
    pub cheap: u8,
    /// The update waited for its route.
    pub waited: u8,
}
