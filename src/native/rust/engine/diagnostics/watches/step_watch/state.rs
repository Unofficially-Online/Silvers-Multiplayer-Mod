//! Everything the step watch keeps, in C's statics' types (tests and the kept C part reach them by C name).
//! Owners: the main thread writes the marks (Interlocked); the probe's Lua thread arms (kept C) and the tests
//! stop; the watch thread owns the rest and writes the counters Interlocked for the UI thread's status.
use x4::thread::Handle;
use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::{
    Delta, Figures, LINE_BYTES, LOADERS, STACK_BYTES, TEARDOWN_STACK_BYTES, THREADS, ThreadTable, Watched,
};

/// The step watch's state (C's swatch_* statics).
#[repr(C, align(16))]
pub struct State {
    /// The marks: written by the main thread, read by the watch thread.
    pub marks: Marks,
    /// The two watched threads: 0 the main thread, 1 the UI thread (X4's MoveWorker) (swatch_threads).
    pub threads: [Watched; 2],
    /// Arming: the probe's Lua thread (the kept C arming) and the tests' stop.
    pub arming: Arming,
    /// The status's counts (Interlocked by the watch thread; the UI thread reads).
    pub counts: Counts,
    /// The open stretch: the watch thread.
    pub stretch: Stretch,
    /// Every thread's look and the asset loaders: the watch thread.
    pub looks: Looks,
    /// The line buffers: the watch thread.
    pub buffers: Buffers,
    /// After a world teardown: the watch thread.
    pub teardown: Teardown,
}

/// Where the main thread is (marks.h).
#[repr(C)]
pub struct Marks {
    /// When the main thread's stretch began (performance counter); 0 while the gate waits for the relay
    /// (swatch_since).
    pub since: AtomicI64,
    /// The mark, SWATCH_FRAME / LOOP / GATE (swatch_where).
    pub at: AtomicI32,
    /// 1 while the stretch is a load (swatch_loading).
    pub loading: AtomicI32,
}

/// Arming and the watch's thread.
#[repr(C)]
pub struct Arming {
    /// The hang threshold in ms (swatch_threshold_ms).
    pub threshold_ms: Cell<u32>,
    /// 1 while the thread runs (swatch_armed).
    pub armed: Cell<i32>,
    /// "off", "watching", "thread", "stopped" or "stop_timeout" (swatch_stage).
    pub stage: Cell<CText>,
    /// The watch's thread (swatch_handle).
    pub handle: Cell<Option<Handle>>,
    /// The event that ends it (swatch_stop_event).
    pub stop_event: Cell<Option<Handle>>,
}

/// The status's counts (volatile LONG64, Interlocked).
#[repr(C)]
pub struct Counts {
    /// Stretches past the threshold (swatch_hangs).
    pub hangs: AtomicI64,
    /// Hangs that got lines (the first SWATCH_HANGS) (swatch_logged).
    pub logged: AtomicI64,
    /// Lines written to the crash note (swatch_lines).
    pub lines: AtomicI64,
    /// The longest stretch seen, ms (swatch_longest_ms).
    pub longest_ms: AtomicI64,
    /// Stacks taken (swatch_samples).
    pub samples: AtomicI64,
    /// Windows calls that failed (swatch_failed).
    pub failed: AtomicI64,
    /// Stack walks that faulted (swatch_faults).
    pub faults: AtomicI64,
    /// Polls (swatch_polls).
    pub polls: AtomicI64,
    /// STEP_HANG_THREADS and STEP_HANG_THREAD lines (swatch_thread_lines).
    pub thread_lines: AtomicI64,
    /// Looks at every thread that worked (swatch_thread_takes).
    pub thread_takes: AtomicI64,
    /// Busy notices the relay took (swatch_busy_sent).
    pub busy_sent: AtomicI64,
}

/// The watch thread's view of the main thread's stretch.
#[repr(C)]
pub struct Stretch {
    /// The gate ran at the last poll (swatch_was_active).
    pub was_active: Cell<i32>,
    /// `base` holds a look (swatch_have_base).
    pub have_base: Cell<i32>,
    /// A hang is open (swatch_open).
    pub open: Cell<i32>,
    /// The open hang's stretch start (swatch_open_since).
    pub open_since: Cell<i64>,
    /// The tick the open hang began at (swatch_open_tick).
    pub open_tick: Cell<u64>,
    /// The open hang's age at the last poll, ms (swatch_open_ms).
    pub open_ms: Cell<u64>,
    /// STEP_HANG lines the open hang has (swatch_open_samples).
    pub open_samples: Cell<u32>,
    /// The next sample at this many thresholds; 0: counted only (swatch_open_next).
    pub open_next: Cell<u32>,
    /// The base of the + figures (swatch_base).
    pub base: Cell<Figures>,
    /// The performance counter of the last busy notice (swatch_busy_at).
    pub busy_at: Cell<i64>,
}

/// Every thread's look and X4's asset loaders.
#[repr(C)]
pub struct Looks {
    /// The last look: the stretch's base, then each sample (swatch_tlast).
    pub last: ThreadTable,
    /// This look (swatch_tnow).
    pub now: ThreadTable,
    /// `last` holds a look (swatch_tlast_set).
    pub last_set: Cell<i32>,
    /// The stretch whose base `last` is (swatch_tbase_since).
    pub base_since: Cell<i64>,
    /// X4's asset loader threads, found at each gate start (swatch_loader_ids).
    pub loader_ids: Cell<[u32; LOADERS]>,
    /// How many of them (swatch_loader_count).
    pub loader_count: Cell<u32>,
    /// Each thread's growth in a sample (lines.h's static d).
    pub deltas: Cell<[Delta; THREADS]>,
}

/// The line buffers (one user: the watch thread).
#[repr(C)]
pub struct Buffers {
    /// A hang line, an end line, a teardown line (swatch_line).
    pub line: Cell<[u8; LINE_BYTES]>,
    /// A STEP_HANG_THREADS or STEP_HANG_THREAD line (swatch_thread_line).
    pub thread_line: Cell<[u8; LINE_BYTES]>,
    /// A chosen thread's stack (lines.h's static stack).
    pub stack: Cell<[u8; STACK_BYTES]>,
}

/// The TEARDOWN_SAMPLE lines.
#[repr(C)]
pub struct Teardown {
    /// Lines written (swatch_teardown_samples).
    pub samples: Cell<u32>,
    /// When the teardown was seen (performance counter; 0: not yet) (swatch_teardown_since).
    pub since: Cell<i64>,
    /// The main and the UI thread's stacks (swatch_teardown_stacks).
    pub stacks: Cell<[[u8; TEARDOWN_STACK_BYTES]; 2]>,
}

/// A zero delta (a static's zeros).
const DELTA_ZERO: Delta = Delta { id: 0, kernel: 0, user: 0, switches: 0, state: 0, wait: 0 };
/// Zero figures (a static's zeros).
const FIGURES_ZERO: Figures = Figures {
    ws: 0,
    peak_ws: 0,
    commit: 0,
    faults: 0,
    avail_phys: 0,
    load: 0,
    io_read: 0,
    io_write: 0,
    io_other: 0,
    io_reads: 0,
    io_writes: 0,
    kernel: 0,
    user: 0,
    main_cpu: 0,
    frame_cpu: 0,
    at: 0,
};

/// The one instance.
pub static STATE: State = State {
    marks: Marks { since: AtomicI64::new(0), at: AtomicI32::new(0), loading: AtomicI32::new(0) },
    threads: [Watched::new(), Watched::new()],
    arming: Arming {
        threshold_ms: Cell::new(0),
        armed: Cell::new(0),
        stage: Cell::new(CText::of(c"off")),
        handle: Cell::new(None),
        stop_event: Cell::new(None),
    },
    counts: Counts {
        hangs: AtomicI64::new(0),
        logged: AtomicI64::new(0),
        lines: AtomicI64::new(0),
        longest_ms: AtomicI64::new(0),
        samples: AtomicI64::new(0),
        failed: AtomicI64::new(0),
        faults: AtomicI64::new(0),
        polls: AtomicI64::new(0),
        thread_lines: AtomicI64::new(0),
        thread_takes: AtomicI64::new(0),
        busy_sent: AtomicI64::new(0),
    },
    stretch: Stretch {
        was_active: Cell::new(0),
        have_base: Cell::new(0),
        open: Cell::new(0),
        open_since: Cell::new(0),
        open_tick: Cell::new(0),
        open_ms: Cell::new(0),
        open_samples: Cell::new(0),
        open_next: Cell::new(0),
        base: Cell::new(FIGURES_ZERO),
        busy_at: Cell::new(0),
    },
    looks: Looks {
        last: ThreadTable::new(),
        now: ThreadTable::new(),
        last_set: Cell::new(0),
        base_since: Cell::new(0),
        loader_ids: Cell::new([0; LOADERS]),
        loader_count: Cell::new(0),
        deltas: Cell::new([DELTA_ZERO; THREADS]),
    },
    buffers: Buffers {
        line: Cell::new([0; LINE_BYTES]),
        thread_line: Cell::new([0; LINE_BYTES]),
        stack: Cell::new([0; STACK_BYTES]),
    },
    teardown: Teardown {
        samples: Cell::new(0),
        since: Cell::new(0),
        stacks: Cell::new([[0; TEARDOWN_STACK_BYTES]; 2]),
    },
};
