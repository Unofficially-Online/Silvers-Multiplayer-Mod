//! Pilot teleport's own constants and the per-slot record (C: the PTELE_* values of ours, ptele_slot).
use x4::{Address, AtomicI64, Cell};

/// The stop reason a failure reports in pilot_inputs' row (PTELE_STOP_REASON).
pub const STOP_REASON: u32 = 222;
/// The digest's start, "PTLEPORT" (PTELE_DOMAIN).
pub const DIGEST_DOMAIN: u64 = 0x5054_4c45_504f_5254;
/// FNV-1a's 64-bit prime (the digest's fold).
pub const FNV_PRIME: u64 = 0x0000_0100_0000_01b3;
/// Rows the probe's ring keeps between two takes (PTELE_ROWS).
pub const ROWS: usize = 8;
/// Bytes of one row, its NUL included (PTELE_ROW).
pub const ROW: usize = 200;
/// Bytes of the taken text: every row, its separator and the dropped count (ptele_take_rows' static out).
pub const TAKEN: usize = ROWS * (ROW + 4) + 48;
/// Floats of X4's place record a board copies (ptele_slot's board_place[16]).
pub const PLACE_FLOATS: usize = 16;
/// The board's digest mark on the slot word (k | 0x100: a board, not a move).
pub const BOARD_MARK: u64 = 0x100;
/// How far the parent walks go up the universe tree (ptele_container, ptele_below).
pub const TREE_DEPTH: u32 = 16;
/// The neighbour's "nothing held" reason text (ptele_why's start, "-").
pub const NO_REASON: &[u8] = b"-";

/// X4's place of a board, 16-byte aligned as X4 reads it (C: ptele_slot's board_place).
#[repr(C, align(16))]
pub struct BoardPlace {
    /// The place's floats as X4 handed them (position first), copied whole.
    pub floats: [Cell<f32>; PLACE_FLOATS],
}
x4::cell_struct!(BoardPlace { floats });

impl BoardPlace {
    /// All zero.
    pub const fn new() -> Self {
        Self { floats: [const { Cell::new(0.0) }; PLACE_FLOATS] }
    }
}

/// One slot's moves and its noted board (C: ptele_slot). The handler writes it on the simulation thread; the death
/// module's pass reads and clears the board; the counters are Interlocked (the status reads them from any thread).
#[repr(C, align(16))]
pub struct TeleportSlot {
    /// Moves applied for the slot.
    pub applied: AtomicI64,
    /// Events held for the slot.
    pub held: AtomicI64,
    /// The runtime ID of the room the last move or board put the slot in.
    pub room: Cell<u64>,
    /// A board is noted and due at the death module's next pass.
    pub board: Cell<i32>,
    /// The noted event's "posted" flag (handed to the success event).
    pub board_flag: Cell<u8>,
    /// The noted room.
    pub board_room: Cell<Address>,
    /// The noted room's runtime ID (the board refuses a room that changed).
    pub board_id: Cell<u64>,
    /// The tick the board was noted at.
    pub board_tick: Cell<u64>,
    /// X4's place in the room, copied at the note.
    pub board_place: BoardPlace,
}
x4::cell_struct!(TeleportSlot {
    applied,
    held,
    room,
    board,
    board_flag,
    board_room,
    board_id,
    board_tick,
    board_place
});

impl TeleportSlot {
    /// An empty slot (the arming's memset).
    pub const fn new() -> Self {
        Self {
            applied: AtomicI64::new(0),
            held: AtomicI64::new(0),
            room: Cell::new(0),
            board: Cell::new(0),
            board_flag: Cell::new(0),
            board_room: Cell::new(Address::NULL),
            board_id: Cell::new(0),
            board_tick: Cell::new(0),
            board_place: BoardPlace::new(),
        }
    }
}
