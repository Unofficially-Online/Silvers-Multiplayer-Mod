//! What the crash note keeps (C's crash_note_* statics). The UI thread arms; any thread's exception reads the
//! arming and counts; the step watch's thread sets `quiet`; leave sets `left`; the line buffers belong to the
//! thread writing a line (the last-chance filter and the exit line share one, as C's).
use x4::guard::{Handler, Vectored};
use x4::{AtomicI32, Cell};

use super::types::{LINE_BYTES, PATH_UNITS};

/// The crash note's state.
#[repr(C, align(16))]
pub struct State {
    /// The note file (0) and the debug log (1), 0-terminated UTF-16, 0 in the first unit for none
    /// (crash_note_path; the UI thread at arm).
    pub path: Cell<[[u16; PATH_UNITS]; 2]>,
    /// The filter and handler we put in.
    pub arming: Arming,
    /// The first-chance budgets' counts.
    pub counts: Counts,
    /// Whether a session world's teardown was seen.
    pub teardown: Teardown,
    /// The thread whose access violations its own guard handles: they write no line (crash_note_quiet; the
    /// step watch's walk). 0: none.
    pub quiet: AtomicI32,
    /// The thread walking a line's chain under a guard (Rust only): an access violation of its own walk is no
    /// first-chance line. 0: none.
    pub walking: AtomicI32,
    /// The line buffers.
    pub buffers: Buffers,
}

/// The arming.
#[repr(C)]
pub struct Arming {
    /// 1 once armed (crash_note_armed; Interlocked).
    pub armed: AtomicI32,
    /// 1 once the last-chance filter wrote its line (crash_note_entered; Interlocked).
    pub entered: AtomicI32,
    /// X4's last-chance filter, run after ours (crash_note_previous).
    pub previous: Cell<Option<Handler>>,
    /// Our vectored handler's registration (crash_note_vectored).
    pub vectored: Cell<Option<Vectored>>,
}

/// The first-chance counts (Interlocked).
#[repr(C)]
pub struct Counts {
    /// Access violations in X4's image (crash_note_first_count).
    pub first: AtomicI32,
    /// Access violations outside X4's image and the gate's module (crash_note_outside_count).
    pub outside: AtomicI32,
    /// Access violations in the gate's own module (crash_note_gate_count).
    pub gate: AtomicI32,
    /// First-chance exceptions of any kind after a teardown (crash_note_after_count).
    pub after: AtomicI32,
}

/// Teardown flags (Interlocked).
#[repr(C)]
pub struct Teardown {
    /// A session world's teardown was seen, kept once seen (crash_note_teardown).
    pub seen: AtomicI32,
    /// The gate stopped because X4 ends the game: the teardown that follows is the session's
    /// (crash_note_left; session/leave sets it).
    pub left: AtomicI32,
}

/// The line buffers (one writer at a time by the thread rule above).
#[repr(C)]
pub struct Buffers {
    /// The last-chance filter's and the exit line (crash_note_line).
    pub line: Cell<[u8; LINE_BYTES]>,
    /// A first-chance line in or outside X4's image or in the gate (crash_note_first_line).
    pub first_line: Cell<[u8; LINE_BYTES]>,
    /// A first-chance line after a teardown (crash_note_after_line).
    pub after_line: Cell<[u8; LINE_BYTES]>,
}

/// The one instance.
pub static STATE: State = State {
    path: Cell::new([[0; PATH_UNITS]; 2]),
    arming: Arming {
        armed: AtomicI32::new(0),
        entered: AtomicI32::new(0),
        previous: Cell::new(None),
        vectored: Cell::new(None),
    },
    counts: Counts {
        first: AtomicI32::new(0),
        outside: AtomicI32::new(0),
        gate: AtomicI32::new(0),
        after: AtomicI32::new(0),
    },
    teardown: Teardown { seen: AtomicI32::new(0), left: AtomicI32::new(0) },
    quiet: AtomicI32::new(0),
    walking: AtomicI32::new(0),
    buffers: Buffers {
        line: Cell::new([0; LINE_BYTES]),
        first_line: Cell::new([0; LINE_BYTES]),
        after_line: Cell::new([0; LINE_BYTES]),
    },
};
