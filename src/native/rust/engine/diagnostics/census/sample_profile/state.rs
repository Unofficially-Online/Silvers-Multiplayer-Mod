//! The UI creates the tables before starting the sampler. The worker writes the totals, and the UI
//! reads them without a lock. A counter can be one sample old. The spike ring has a single writer and
//! a single reader. Publication happens only after the worker has filled the entire row.
use core::sync::atomic::{AtomicI64, AtomicU32, AtomicU64};

use x4::thread::Handle;
use x4::{Address, CText, Cell};

use super::types::*;
use super::x4_needs;

/// One counting table with its UI snapshot.
pub struct Table {
    /// The worker adds samples here.
    pub counts: [Bucket; BUCKETS],
    /// The UI collects these entries on the first non-mark row.
    pub top: Cell<[Count; TOP]>,
    /// Number of valid entries in the snapshot.
    pub len: Cell<u32>,
}

impl Table {
    /// An empty fixed-size hash table and its unused snapshot.
    const fn new() -> Self {
        Self {
            counts: [const { Bucket::new() }; BUCKETS],
            top: Cell::new([Count::EMPTY; TOP]),
            len: Cell::new(0),
        }
    }
}

/// Totals published by the worker. Each has one writer.
pub struct Totals {
    /// Successful suspends including samples with no readable frames.
    pub samples: AtomicU64,
    /// Samples taken during the selected pass.
    pub step: AtomicU64,
    /// Samples with at least one frame.
    pub walked: AtomicU64,
    /// Samples starting inside the game.
    pub leaf_x4: AtomicU64,
    /// Samples starting inside the gate.
    pub leaf_gate: AtomicU64,
    /// Samples starting in another image.
    pub leaf_other: AtomicU64,
    /// Samples outside the inventoried images.
    pub leaf_unknown: AtomicU64,
    /// Walks that reached the frame limit.
    pub truncated: AtomicU64,
    /// Samples without frames.
    pub unwalked: AtomicU64,
    /// Exceptions caught in the suspended walk.
    pub faults: AtomicU64,
    /// Unavailable targets, failed suspends or missing contexts.
    pub failed: AtomicU64,
    /// Keys that did not fit their table.
    pub dropped: AtomicU64,
    /// Total number of frames examined.
    pub frames: AtomicU64,
    /// Total time spent sampling in microseconds.
    pub pause_us: AtomicU64,
    /// Longest single pause in microseconds.
    pub pause_max_us: AtomicU64,
    /// Successful transitions to a new target.
    pub retargets: AtomicU64,
}

/// Storage for one pass, private to the worker.
pub struct Window {
    /// The performance counter when this pass started.
    pub start: Cell<u64>,
    /// The tick at the first sample of this pass.
    pub tick: Cell<u64>,
    /// The last sample time, including samples beyond capacity.
    pub last: Cell<u64>,
    /// The number of samples stored.
    pub n: Cell<u32>,
    /// Samples discarded when the window filled.
    pub lost: Cell<u32>,
    /// Masks of functions seen on each stack.
    pub seen: Cell<[u64; SAMPLES]>,
    /// Keys of the innermost game functions or call sites.
    pub inner: Cell<[u32; SAMPLES]>,
    /// Encoded module and offset for each captured frame.
    pub stack: Cell<[[u64; FRAMES]; SAMPLES]>,
    /// Number of frames per stack.
    pub depth: Cell<[u8; SAMPLES]>,
    /// Scratch indices sorted by key and time.
    pub order: Cell<[u32; SAMPLES]>,
}

/// The sampling session and the tables its native fixtures inspect.
#[repr(C, align(16))]
pub struct State {
    /// Module handles collected once by the UI.
    pub handles: Cell<[usize; MODULES]>,
    /// Loaded modules in ascending address order.
    pub modules: Cell<[Module; MODULES]>,
    /// Number of valid entries in the module directory.
    pub module_count: Cell<u32>,
    /// Index of the game image.
    pub x4: Cell<u32>,
    /// Index of the module holding this sampler.
    pub own: Cell<u32>,
    /// Inclusive function counts in row order.
    pub marks: [Mark; MARKS],
    /// First game function or call site in each sample.
    pub inner: Table,
    /// Innermost gate function in each sample.
    pub gate: Table,
    /// Up to two distinct callers of the first gate function.
    pub callers: Table,
    /// Gate function offsets encoded in caller keys.
    pub leaves: Cell<[u32; 256]>,
    /// Number of offsets assigned so far.
    pub leaf_count: Cell<u32>,
    /// Sample totals read by the UI.
    pub totals: Totals,
    /// The period chosen at arming.
    pub period_ms: Cell<u32>,
    /// A repeated arming must match the first period.
    pub armed: Cell<i32>,
    /// Stage reached during setup or shutdown.
    pub stage: Cell<CText>,
    /// The UI owns the worker handle.
    pub thread: Cell<Option<Handle>>,
    /// The UI signals this event before waiting for the worker.
    pub stop_event: Cell<Option<Handle>>,
    /// The worker changes this handle only between samples.
    pub target: Cell<Option<Handle>>,
    /// Stack bounds come from the current target's thread environment block.
    pub teb: Cell<Address>,
    /// The worker changes this ID when it follows another thread.
    pub target_id: Cell<u32>,
    /// Thread query function resolved before sampling starts.
    pub query: Cell<Address>,
    /// The UI may redirect the sampler to the region or traffic pass.
    pub other: AtomicU32,
    /// First busy observation of the alternate pass.
    pub other_started: Cell<u64>,
    /// Worker scratch space for a single stack.
    pub pcs: Cell<[usize; DEPTH]>,
    /// Minimum pass duration for a spike row, set by the UI.
    pub spike_us: Cell<u64>,
    /// The encoded stack of the current sample.
    pub note_stack: Cell<[u64; FRAMES]>,
    /// Number of valid frame codes.
    pub note_depth: Cell<u32>,
    /// Samples accumulated for the active pass.
    pub window: Window,
    /// Completed rows awaiting a UI read.
    pub spikes: Cell<[Spike; RING]>,
    /// The worker advances the head after publishing.
    pub spike_head: AtomicI64,
    /// The UI advances the tail after reading.
    pub spike_tail: AtomicI64,
    /// Windows discarded while the ring was full.
    pub spike_dropped: Cell<u64>,
    /// Completed windows, including short passes.
    pub spike_windows: Cell<u64>,
    /// Short module names cached by the UI on first use.
    pub names: Cell<[[u8; 16]; MODULES]>,
}

/// The single session shared with the native test and the UI.
pub static STATE: State = State {
    handles: Cell::new([0; MODULES]),
    modules: Cell::new([Module::EMPTY; MODULES]),
    module_count: Cell::new(0),
    x4: Cell::new(UNKNOWN),
    own: Cell::new(UNKNOWN),
    marks: x4_needs::marks(),
    inner: Table::new(),
    gate: Table::new(),
    callers: Table::new(),
    leaves: Cell::new([0; 256]),
    leaf_count: Cell::new(0),
    totals: Totals {
        samples: AtomicU64::new(0),
        step: AtomicU64::new(0),
        walked: AtomicU64::new(0),
        leaf_x4: AtomicU64::new(0),
        leaf_gate: AtomicU64::new(0),
        leaf_other: AtomicU64::new(0),
        leaf_unknown: AtomicU64::new(0),
        truncated: AtomicU64::new(0),
        unwalked: AtomicU64::new(0),
        faults: AtomicU64::new(0),
        failed: AtomicU64::new(0),
        dropped: AtomicU64::new(0),
        frames: AtomicU64::new(0),
        pause_us: AtomicU64::new(0),
        pause_max_us: AtomicU64::new(0),
        retargets: AtomicU64::new(0),
    },
    period_ms: Cell::new(0),
    armed: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    thread: Cell::new(None),
    stop_event: Cell::new(None),
    target: Cell::new(None),
    teb: Cell::new(Address::NULL),
    target_id: Cell::new(0),
    query: Cell::new(Address::NULL),
    other: AtomicU32::new(0),
    other_started: Cell::new(0),
    pcs: Cell::new([0; DEPTH]),
    spike_us: Cell::new(0),
    note_stack: Cell::new([0; FRAMES]),
    note_depth: Cell::new(0),
    window: Window {
        start: Cell::new(0),
        tick: Cell::new(0),
        last: Cell::new(0),
        n: Cell::new(0),
        lost: Cell::new(0),
        seen: Cell::new([0; SAMPLES]),
        inner: Cell::new([0; SAMPLES]),
        stack: Cell::new([[0; FRAMES]; SAMPLES]),
        depth: Cell::new([0; SAMPLES]),
        order: Cell::new([0; SAMPLES]),
    },
    spikes: Cell::new([Spike::EMPTY; RING]),
    spike_head: AtomicI64::new(0),
    spike_tail: AtomicI64::new(0),
    spike_dropped: Cell::new(0),
    spike_windows: Cell::new(0),
    names: Cell::new([[0; 16]; MODULES]),
};
