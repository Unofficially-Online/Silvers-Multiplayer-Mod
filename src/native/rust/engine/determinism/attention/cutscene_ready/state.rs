//! Everything the module keeps, in C's statics' types (tests read them by their C names through c_api.rs).
//! Owners: the UI thread arms; the frame thread's pass writes the table, counters and rows; the Lua row method
//! drains the rows (the same thread in a session); failures is Interlocked.
use x4::{Address, AtomicI64, CText, Cell, Flag};

use super::c_api::Functions;
use super::types::*;

/// The module's state (C's cr_* statics).
#[repr(C, align(16))]
pub struct State {
    /// X4's functions (filled at arming from the image), or a test's.
    pub functions: Cell<Functions>,
    /// The cutscenes seen.
    pub table: Cell<[Seen; TABLE]>,
    /// Armed: the pass runs.
    pub armed: Flag,
    /// The site holds our jump.
    pub patched: Flag,
    /// The stop put X4's bytes back.
    pub restored: Flag,
    /// Pins: 0 unchecked, 1 ok, -1 not this build.
    pub pins_checked: Cell<i32>,
    /// Ready events posted.
    pub posted: Cell<u64>,
    /// Cutscenes gone before their deadline.
    pub dropped: Cell<u64>,
    /// Cutscenes seen.
    pub seen: Cell<u64>,
    /// Passes made.
    pub frames: Cell<u64>,
    /// The last posted cutscene's ID.
    pub last_id: Cell<u64>,
    /// The tick of the last post.
    pub last_tick: Cell<u64>,
    /// Failures (any thread, Interlocked); one stops the gate.
    pub failures: AtomicI64,
    /// The last stage, or why it failed.
    pub stage: Cell<CText>,
    /// The image, or a test region.
    pub base: Cell<Address>,
    /// The rows ring.
    pub rows: Cell<[[u8; ROW_BYTES]; ROWS]>,
    /// Rows written.
    pub row_head: Cell<u32>,
    /// Rows read.
    pub row_tail: Cell<u32>,
}

/// The one instance.
pub static STATE: State = State {
    functions: Cell::new(Functions::NONE),
    table: Cell::new([Seen::FREE; TABLE]),
    armed: Flag::new(false),
    patched: Flag::new(false),
    restored: Flag::new(false),
    pins_checked: Cell::new(0),
    posted: Cell::new(0),
    dropped: Cell::new(0),
    seen: Cell::new(0),
    frames: Cell::new(0),
    last_id: Cell::new(0),
    last_tick: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"off")),
    base: Cell::new(Address::NULL),
    rows: Cell::new([[0; ROW_BYTES]; ROWS]),
    row_head: Cell::new(0),
    row_tail: Cell::new(0),
};
