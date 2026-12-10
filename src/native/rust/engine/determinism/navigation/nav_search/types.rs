//! The nav search's modes, constants and its per-thread record (C's nav_search/types.h).
use x4::c::Opaque;

/// The stop reason of a changed site at a gate tick (NAVS_STOP_REASON; 250 anim load, 251 present rng).
pub const STOP_REASON: u32 = 252;
/// A limit at or below it is no limit (NAVS_UNLIMITED, X4's own constant).
pub const UNLIMITED: f64 = -0.9999;
/// Steps a second of limit: about ten times the largest search that found a path, far below a stock time-out
/// (NAVS_RATE).
pub const RATE: u64 = 100_000;
/// The largest rate gate.nav_search accepts (NAVS_RATE_MAX).
pub const RATE_MAX: u64 = 1_000_000_000;
/// What a step beyond the budget adds to the start: an age past every limit a caller passes (NAVS_PAST).
pub const PAST: i64 = 0x4000_0000_0000_0000;
/// The largest budget (C's `(uint64_t)1e18`).
pub const BUDGET_MAX: u64 = 1_000_000_000_000_000_000;
/// The rows' buffer: at most this many bytes (NAVS_CAP).
pub const CAP: usize = 8 << 20;
/// The rows' buffer's first size.
pub const FIRST_CAPACITY: usize = 1 << 20;
/// Bytes of one NAV_SEARCH row's buffer (C's `char row[300]`).
pub const ROW_BYTES: usize = 300;
/// Bytes of the status method's buffer (C's `char out[600]`).
pub const STATUS_BYTES: usize = 600;
/// Return addresses at or above this RVA are not shown as the caller (C's `X4R(back) < 0x7fffffffu`).
pub const CALLER_RVA_END: u32 = 0x7fff_ffff;

/// The mode (NAVS_OFF / NAVS_OBSERVE / NAVS_STEPS).
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Mode(i32);

impl Mode {
    /// Not armed (NAVS_OFF).
    pub const OFF: Mode = Mode(0);
    /// X4's clock kept; its give-up is counted (NAVS_OBSERVE).
    pub const OBSERVE: Mode = Mode(1);
    /// A search stops after its budget of steps (NAVS_STEPS).
    pub const STEPS: Mode = Mode(2);

    /// The value C keeps in navs_mode.
    pub const fn value(self) -> i32 {
        self.0
    }

    /// The mode a gate.nav_search name asks for (OFF for any other; C's strcmp of the text to its first 0).
    pub fn of_name(name: Option<&[u8]>) -> Mode {
        let name = name.map(|text| text.split(|&b| b == 0).next().unwrap_or(text));
        match name {
            Some(b"steps") => Mode::STEPS,
            Some(b"observe") => Mode::OBSERVE,
            _ => Mode::OFF,
        }
    }
}

/// How a loop run stopped: 0 by itself, 'b' the budget, 't' X4's clock in 'observe'.
pub const STOP_BUDGET: u8 = b'b';
/// The run stopped by X4's own clock comparison ('observe').
pub const STOP_CLOCK: u8 = b't';

/// One thread's search in progress (C: navs_thread_t, 48 bytes, its tail padding explicit): steps of the loop's
/// current run, its budget and limit, how it stopped; the watch's sum over the loop runs of one search call.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct ThreadSearch {
    /// Steps of the loop's current run.
    pub steps: u64,
    /// The run's budget (u64::MAX: unlimited).
    pub budget: u64,
    /// The watch's sum of nodes over the call's loop runs.
    pub total: u64,
    /// The step count at which the run stopped (the nodes taken before the stop).
    pub stop_steps: u64,
    /// The run's limit in seconds, as X4's loop has it.
    pub limit: f64,
    /// The loop runs of the watched call.
    pub runs: u32,
    /// How the run stopped (0, STOP_BUDGET, STOP_CLOCK).
    pub stop: u8,
    /// 1 while a run is counted and not yet closed.
    pub open: u8,
    /// C's tail padding.
    pub pad: [u8; 2],
}
x4::plain_struct!(ThreadSearch { steps, budget, total, stop_steps, limit, runs, stop, open, pad });

/// X4's search as the trampoline runs it (C's navs_fn): a..d, the radius, f, g, the limit; the path length or
/// -1 for no path.
pub type SearchFn = extern "C" fn(Opaque, Opaque, Opaque, Opaque, f32, Opaque, u8, f64) -> f32;

/// The rows' sink (crash_note_write): the bytes and their count.
pub type SinkFn = extern "C" fn(*const x4::c::c_char, x4::c::c_int);
