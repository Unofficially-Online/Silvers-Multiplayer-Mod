//! The traffic and region records live in C. Render, diagnostics and join also read individual fields.
use x4::{Address, CText, Cell};

/// No join or observation requested.
pub const OFF: i32 = 0;
/// Wait for completion and seed the next pass.
pub const SYNC: i32 = 1;
/// Count a busy pass without blocking.
pub const OBSERVE: i32 = 2;
/// Maximum number of candidate return addresses retained in a stall sample.
pub const FRAMES: usize = 6;
/// First sample of an unusually slow pass.
pub const STALL_MS: u64 = 1000;
/// Budget for waiting for the worker park on a region request.
pub const RECORD_US: i64 = 20_000;
/// Maximum number of frames between pass starts.
pub const STRIDE_MAX: u32 = 16;
/// Hold traffic beginning this many ticks before a join save.
pub const BEFORE: u64 = 6;
/// Hold traffic through this many ticks after a join save.
pub const AFTER: u64 = 2;
/// Maximum slice of the main thread's shutdown wait.
pub const QUIT_MS: u32 = 16;
/// The shutdown's endless wait: one row this often (ms) while the MoveWorker lives.
pub const NOTE_MS: u64 = 5000;
/// The shutdown's endless wait ends X4 itself after this long (ms), a row first.
pub const GIVE_UP_MS: u64 = 30000;
/// The quit wait's act: wait a slice (MT_QUIT_WAIT).
pub const ACT_WAIT: i32 = 0;
/// The quit wait's act: the armed save with the world held, then the owed pass (MT_QUIT_SAVE_HELD).
pub const ACT_SAVE_HELD: i32 = 1;
/// The quit wait's act: the armed save cancelled (the world going) and its jobs waited for (MT_QUIT_SAVE_GOING).
pub const ACT_SAVE_GOING: i32 = 2;
/// The quit wait's act: the owed pass alone (MT_QUIT_PAY).
pub const ACT_PAY: i32 = 3;
/// The quit wait's act: the long-wait row (MT_QUIT_NOTE).
pub const ACT_NOTE: i32 = 4;
/// The quit wait's act: the end of X4 (MT_QUIT_GIVE_UP).
pub const ACT_GIVE_UP: i32 = 5;

/// One pass, shared with the test program and the render and session modules.
#[repr(C)]
pub struct Pass {
    /// Short name in the gate.
    pub name: Cell<CText>,
    /// X4 thread name as a NUL-terminated wide string.
    pub thread: Cell<Address>,
    /// Task pointer's image location.
    pub global: Cell<u32>,
    /// Critical section protecting the ready byte.
    pub lock: Cell<u32>,
    /// Offset of the ready byte.
    pub ready: Cell<u32>,
    /// Per-pass cap on waiting for completion.
    pub timeout_ms: Cell<u32>,
    /// Domain separating this pass's random stream.
    pub domain: Cell<u64>,
    /// Selected mode.
    pub mode: Cell<i32>,
    /// A previous sync seed exists.
    pub seeded: Cell<i32>,
    /// A previous observed word exists.
    pub sampled: Cell<i32>,
    /// The gate cleared ready to suppress a kick.
    pub held: Cell<i32>,
    /// Cached TLS slot zero of the pass thread.
    pub slot: Cell<Address>,
    /// Thread used for stall samples.
    pub thread_id: Cell<u32>,
    /// Completed joins.
    pub joins: Cell<u64>,
    /// Busy observations or joins that had to wait.
    pub busy: Cell<u64>,
    /// Observations with no confirmed worker park.
    pub unknown: Cell<u64>,
    /// Joins without a live task.
    pub absent: Cell<u64>,
    /// Duration of the most recent wait.
    pub wait_us: Cell<u64>,
    /// Longest wait.
    pub max_wait_us: Cell<u64>,
    /// Sum of all waits.
    pub total_wait_us: Cell<u64>,
    /// Writes of a new random seed.
    pub seeds: Cell<u64>,
    /// Last measured draw distance.
    pub draws: Cell<u64>,
    /// Sum of measured draws.
    pub total_draws: Cell<u64>,
    /// Distances that could not be resolved.
    pub draws_unknown: Cell<u64>,
    /// Random word at the last idle point.
    pub word: Cell<u64>,
    /// Most recent replacement seed.
    pub seed: Cell<u64>,
    /// Samples after successful suspension.
    pub stalls: Cell<u64>,
    /// Longest sampled wait.
    pub stall_ms: Cell<u64>,
    /// Issued tick of that sample.
    pub stall_tick: Cell<u64>,
    /// Instruction pointer, translated back to the original image.
    pub stall_rip: Cell<u32>,
    /// Text addresses found on the thread stack.
    pub stall_stack: Cell<[u32; FRAMES]>,
    /// Number of valid stack words.
    pub stall_depth: Cell<u32>,
}

impl Pass {
    /// Keep the configuration, slot and thread id, clearing all run-specific counters.
    pub fn reset(&self) {
        self.mode.set(OFF);
        self.held.set(0);
        self.sampled.set(0);
        self.seeded.set(0);
        self.total_wait_us.set(0);
        self.max_wait_us.set(0);
        self.wait_us.set(0);
        self.absent.set(0);
        self.unknown.set(0);
        self.busy.set(0);
        self.joins.set(0);
        self.seed.set(0);
        self.word.set(0);
        self.draws_unknown.set(0);
        self.total_draws.set(0);
        self.draws.set(0);
        self.seeds.set(0);
        self.stall_tick.set(0);
        self.stall_ms.set(0);
        self.stalls.set(0);
        self.stall_rip.set(0);
        self.stall_depth.set(0);
        self.stall_stack.set([0; FRAMES]);
    }
}
