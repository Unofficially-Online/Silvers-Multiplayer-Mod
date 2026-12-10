//! What Travel determinism keeps. The install is written on the UI thread at arming and restore (the kept C part,
//! through the C names); the pass counters and the batch timings by the pathing thread; the join timings by the
//! MoveWorker; forwarded jobs and failures interlocked.
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{NO_TICK, POST_PARTS, PRE_PARTS};

/// The install, the pass, the join's timing (C's travel_determinism.h statics).
#[repr(C, align(16))]
pub struct State {
    /// X4's two code words before the patch (kept C arming).
    pub original: Cell<[u64; 2]>,
    /// The two code words with our rel32 (kept C arming).
    pub patched: Cell<[u64; 2]>,
    /// Which of the two words is ours (kept C arming and restore).
    pub site_patched: Cell<[i32; 2]>,
    /// Both words are ours.
    pub installed: Flag,
    /// The restore put both words back.
    pub restored: Flag,
    /// The queue wrapper runs batches inline (interlocked; kept C arming and restore).
    pub active: AtomicI32,
    /// The tick of the current pass (NO_TICK before the first).
    pub tick: Cell<u64>,
    /// Passes seen.
    pub passes: Cell<u64>,
    /// Batches run inline, over all passes.
    pub batches: Cell<u64>,
    /// Agents of this pass's batches.
    pub pass_agents: Cell<u64>,
    /// Agents without a saved ID, over all passes.
    pub unmapped: Cell<u64>,
    /// This pass's order hash (FNV-1a over the members' saved IDs, in visiting order).
    pub pass_hash: Cell<u64>,
    /// This pass's batch jobs' time (us).
    pub last_us: Cell<u64>,
    /// The longest pass's batch jobs' time (us).
    pub max_us: Cell<u64>,
    /// Batches of this pass so far.
    pub ordinal: Cell<u32>,
    /// Jobs passed on to X4's queue (interlocked).
    pub forwarded: AtomicI64,
    /// Batches that could not run inline (interlocked).
    pub failures: AtomicI64,
    /// The last step of arming or of a batch.
    pub stage: Cell<CText>,
    /// QPC at this pass's first batch.
    pub first_qpc: Cell<u64>,
    /// QPC at the end of this pass's last batch so far.
    pub last_qpc: Cell<u64>,
    /// The last join: the MoveWorker's work before the release (us).
    pub rel_pre_us: Cell<u64>,
    /// The last join: the wait for the pass (us).
    pub rel_wait_us: Cell<u64>,
    /// The last join: the work after it (us).
    pub rel_post_us: Cell<u64>,
    /// The last pass: release to its first batch (us).
    pub head_us: Cell<u64>,
    /// The last pass: first batch to the end of the last (us).
    pub span_us: Cell<u64>,
    /// The last pass: end of the last batch to the join (us).
    pub tail_us: Cell<u64>,
    /// Sum of rel_pre_us over every join.
    pub sum_pre_us: Cell<u64>,
    /// Sum of rel_wait_us.
    pub sum_wait_us: Cell<u64>,
    /// Sum of rel_post_us.
    pub sum_post_us: Cell<u64>,
    /// Sum of head_us over the passes timed whole.
    pub sum_head_us: Cell<u64>,
    /// Sum of span_us.
    pub sum_span_us: Cell<u64>,
    /// Sum of tail_us.
    pub sum_tail_us: Cell<u64>,
    /// Sum of the passes' batch job time.
    pub sum_pass_us: Cell<u64>,
    /// QPC's frequency, queried at the first timing (C's function-static).
    pub qpc_frequency: Cell<i64>,
    /// Sums of the post-join parts (us).
    pub sum_post_part_us: Cell<[u64; POST_PARTS]>,
    /// The last join's post parts (us).
    pub last_post_part_us: Cell<[u64; POST_PARTS]>,
    /// Sums of the pre-release parts (us).
    pub sum_pre_part_us: Cell<[u64; PRE_PARTS]>,
    /// The last release's pre parts (us).
    pub last_pre_part_us: Cell<[u64; PRE_PARTS]>,
}

/// The one state.
pub static STATE: State = State {
    original: Cell::new([0; 2]),
    patched: Cell::new([0; 2]),
    site_patched: Cell::new([0; 2]),
    installed: Flag::new(false),
    restored: Flag::new(false),
    active: AtomicI32::new(0),
    tick: Cell::new(NO_TICK),
    passes: Cell::new(0),
    batches: Cell::new(0),
    pass_agents: Cell::new(0),
    unmapped: Cell::new(0),
    pass_hash: Cell::new(0),
    last_us: Cell::new(0),
    max_us: Cell::new(0),
    ordinal: Cell::new(0),
    forwarded: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
    first_qpc: Cell::new(0),
    last_qpc: Cell::new(0),
    rel_pre_us: Cell::new(0),
    rel_wait_us: Cell::new(0),
    rel_post_us: Cell::new(0),
    head_us: Cell::new(0),
    span_us: Cell::new(0),
    tail_us: Cell::new(0),
    sum_pre_us: Cell::new(0),
    sum_wait_us: Cell::new(0),
    sum_post_us: Cell::new(0),
    sum_head_us: Cell::new(0),
    sum_span_us: Cell::new(0),
    sum_tail_us: Cell::new(0),
    sum_pass_us: Cell::new(0),
    qpc_frequency: Cell::new(0),
    sum_post_part_us: Cell::new([0; POST_PARTS]),
    last_post_part_us: Cell::new([0; POST_PARTS]),
    sum_pre_part_us: Cell::new([0; PRE_PARTS]),
    last_pre_part_us: Cell::new([0; PRE_PARTS]),
};
