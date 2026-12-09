//! UI exports' limits (C's ui_exports/types.h; c_api.rs compares each with its C macro at start), the common
//! handler's frame offsets, the query names, the census row and the captured call's record.
use x4::{AtomicI64, Cell};

/// Exports redirected at most (UX_MAX).
pub const MAX: usize = 4096;
/// Bytes of one export's stub on our page (UX_STUB: mov eax,i; jmp common).
pub const STUB: usize = 16;
/// Where the stubs start on our page (4 KiB in; the common handler lies at 0).
pub const STUBS_AT: usize = 4096;
/// Census rows kept (UX_RING).
pub const RING: usize = 8192;
/// Census rows per export (UX_ROWS_PER_EXPORT): its first calls only.
pub const ROWS_PER_EXPORT: i64 = 4;
/// Census rows per tick (UX_ROWS_PER_TICK).
pub const ROWS_PER_TICK: i64 = 64;
/// Our page's bytes (UX_PAGE_BYTES: the common handler's 4 KiB, then the stubs).
pub const PAGE_BYTES: usize = MAX * STUB + STUBS_AT;
/// Arguments per relayed export (UX_KINDS); a kind string has one more byte for its NUL.
pub const KINDS: usize = 12;
/// The longest relayed string in bytes (UX_STRING).
pub const STRING: usize = 64;
/// Encoded bytes per captured call (UX_RECORD).
pub const RECORD: usize = 200;
/// Captured calls waiting for the probe (UX_QUEUE).
pub const QUEUE: usize = 64;
/// Not armed (UX_OFF).
pub const MODE_OFF: i32 = 0;
/// Count the calls, call every export (UX_OBSERVE).
pub const MODE_OBSERVE: i32 = 1;
/// Refuse marked exports, capture relayed ones (UX_BLOCK).
pub const MODE_BLOCK: i32 = 2;
/// The boot phase in which the gate admits frames (C's `boot_phase == 3`).
pub const ADMITTED_PHASE: i32 = 3;
/// The image size ux_arm walks (C's literal: one past the 9.00 image's last byte).
pub const IMAGE_BYTES: usize = x4::data::image::rva::END as usize;

/// The common handler's frame word of each integer register argument: rcx, rdx, r8, r9 (C's offsets above
/// rsp after the handler's sub).
pub const INTEGER_HOMES: [usize; 4] = [128, 120, 112, 104];
/// Where the frame holds xmm0 (32 bytes above rsp); xmm1..3 follow 16 bytes apart.
pub const FLOAT_HOMES_AT: usize = 32;
/// Bytes between two saved xmm registers.
pub const FLOAT_HOME_BYTES: usize = 16;
/// Where the caller's stack arguments start in the frame (the fifth argument).
pub const STACK_ARGS_AT: usize = 176;
/// Arguments passed in registers.
pub const REGISTER_ARGS: usize = 4;

/// Name prefixes that read as queries (UX_QUERY): such exports are left alone when the next letter is not a
/// lowercase one ("Is" in IsX, not in "Issue").
pub const QUERY_PREFIXES: [&[u8]; 16] = [
    b"Get", b"Is", b"Has", b"Can", b"Are", b"Was", b"Does", b"Find", b"Count", b"Check", b"Query",
    b"Compare", b"Convert", b"Should", b"Will", b"Read",
];
/// The userdata view's own export, never redirected (session/userdata.h).
pub const USER_DATA_EXPORT: &[u8] = b"SetUserData";
/// The relay kinds mark_relay accepts: U a UniverseID, q a 64-bit integer, i 32, b 8, f float, d double, s text.
pub const RELAY_KINDS: &[u8] = b"Uqibfds";
/// A census row's thread name by its number: 0 the UI thread, 1 the main thread, 2 any other.
pub const THREAD_NAMES: [&str; 3] = ["ui", "main", "other"];
/// The census row's thread number of the UI thread.
pub const THREAD_UI: u8 = 0;
/// The census row's thread number of the main thread.
pub const THREAD_MAIN: u8 = 1;
/// The census row's thread number of any other thread.
pub const THREAD_OTHER: u8 = 2;

/// One census row (C's ux_row_t), written field by field by any thread; `ready` is -1 while it is written and
/// the row's index once it is (published with an interlocked exchange).
#[repr(C)]
pub struct RowCells {
    /// The row's index when complete, -1 while being written.
    pub ready: AtomicI64,
    /// The tick the call came in.
    pub tick: Cell<u64>,
    /// The hooked export's index.
    pub index: Cell<u32>,
    /// THREAD_UI, THREAD_MAIN or THREAD_OTHER.
    pub thread: Cell<u8>,
    /// 1 when the call was refused.
    pub blocked: Cell<u8>,
}
x4::cell_struct!(RowCells { ready, tick, index, thread, blocked });

/// An empty census row (the zeroed ring).
#[allow(clippy::declare_interior_mutable_const)]
pub const NO_ROW: RowCells = RowCells {
    ready: AtomicI64::new(0),
    tick: Cell::new(0),
    index: Cell::new(0),
    thread: Cell::new(0),
    blocked: Cell::new(0),
};

/// One captured call waiting for the probe (C's ux_capture_t): the index then the encoded arguments.
#[derive(Clone, Copy)]
pub struct Capture {
    /// Bytes used.
    pub length: u16,
    /// The record.
    pub bytes: [u8; RECORD],
}

/// An empty captured call (the zeroed queue).
pub const NO_CAPTURE: Capture = Capture { length: 0, bytes: [0; RECORD] };
