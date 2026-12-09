//! The worker's pinned head, its tests and entries, the voice and text values X4's worker tests, the row ring.
use x4::Cell;

/// The worker's pinned head bytes (C: IFB_HEAD_SIZE).
pub const HEAD_SIZE: usize = 41;
/// The worker's option and state tests pinned (C: ifb_tests).
pub const TEST_COUNT: usize = 5;
/// The three entries' calls of the worker (C: ifb_entry_calls).
pub const ENTRY_CALL_COUNT: usize = 3;
/// A call's length: e8 and its rel32.
pub const CALL_BYTES: usize = 5;
/// The call opcode (e8 rel32).
pub const CALL_REL32: u8 = 0xe8;
/// The trampoline's offset on the page: X4's first instruction, then on (C: IFB_TRAMPOLINE).
pub const TRAMPOLINE: usize = 0x20;
/// The ring's rows (C: IFB_ROWS).
pub const ROWS: usize = 64;
/// The room a row needs before it is written into the text (C's `n + 200 < capacity`).
pub const ROW_ROOM: usize = 200;
/// The voice option X4's worker speaks with (its `cmp r9d,2`).
pub const VOICE_SPOKEN: i32 = 2;
/// The manager's state with voice only (C: IFB_STATE's 3).
pub const STATE_VOICE: u32 = 3;
/// The manager's state with text and voice (C: IFB_STATE's 4).
pub const STATE_TEXT_AND_VOICE: u32 = 4;
/// A row of the input's own client.
pub const KIND_OWN: u32 = 0;
/// A row held: another player's input, or a catch-up.
pub const KIND_HELD: u32 = 1;
/// A row passed as it came: not a replayed input.
pub const KIND_PASSED: u32 = 2;

/// One worker call (C's ifb_row_t): written on the UI thread, read on the main thread.
#[repr(C)]
pub struct FeedbackRow {
    /// The gate's tick.
    pub tick: Cell<u64>,
    /// The entry the worker returns to (9.00 RVA; 0 outside the image).
    pub site: Cell<u32>,
    /// That entry's caller, the input (9.00 RVA; 0 none).
    pub caller: Cell<u32>,
    /// The worker's line argument.
    pub line: Cell<i32>,
    /// The input's slot (0: not a replayed input).
    pub owner: Cell<u8>,
    /// KIND_OWN, KIND_HELD or KIND_PASSED.
    pub kind: Cell<u8>,
    /// The text option as it came.
    pub text: Cell<u8>,
    /// The voice option as it came.
    pub voice: Cell<u8>,
    /// The manager's state.
    pub state: Cell<u8>,
    /// The worker drew from the thread's word.
    pub drew: Cell<u8>,
}
x4::cell_struct!(FeedbackRow { tick, site, caller, line, owner, kind, text, voice, state, drew });

impl FeedbackRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            site: Cell::new(0),
            caller: Cell::new(0),
            line: Cell::new(0),
            owner: Cell::new(0),
            kind: Cell::new(0),
            text: Cell::new(0),
            voice: Cell::new(0),
            state: Cell::new(0),
            drew: Cell::new(0),
        }
    }
}
