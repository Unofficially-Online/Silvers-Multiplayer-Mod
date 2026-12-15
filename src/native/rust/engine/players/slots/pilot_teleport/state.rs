//! What pilot teleport keeps. Armed on the UI thread before the first tick; the handler, the board and the undock
//! key on the simulation thread inside the step; the rows taken by the probe's frame between steps; the restore on
//! the frame thread; the status row from any thread.
use x4::{AtomicI64, CText, Cell};

use super::c_api::{HandlerFn, MayFn, NoticeFn, PLAYER_SLOTS, RoomFn, RoomOkFn, SetCameraFn, TeleportToFn};
use super::types::{DIGEST_DOMAIN, ROW, ROWS, TAKEN, TeleportSlot};

/// The module's counters (C's volatile LONG64 ptele_* counts, Interlocked; reset at arming).
#[repr(C)]
pub struct Counts {
    /// Moves applied (the handler, a walking slot).
    pub applied: AtomicI64,
    /// Events for a slot's player held (not applied, not noted).
    pub held: AtomicI64,
    /// Events whose room X4's handler refuses (X4's failure event only).
    pub refused: AtomicI64,
    /// Events handed to X4's handler (its own player, every other entity).
    pub passed: AtomicI64,
    /// Cameras the restore gave back to this client's own player.
    pub cameras_back: AtomicI64,
    /// Slot players the restore took off X4's tree.
    pub taken_off: AtomicI64,
    /// Slot players the restore left where X4 holds them.
    pub kept: AtomicI64,
    /// Boards noted.
    pub board_noted: AtomicI64,
    /// Boards done.
    pub board_done: AtomicI64,
    /// Boards whose room, suit or slot was gone at the pass.
    pub board_gone: AtomicI64,
    /// Undock keys on foot.
    pub keys: AtomicI64,
    /// Undock keys that moved the player.
    pub keys_moved: AtomicI64,
    /// Undock keys with nothing to do.
    pub keys_none: AtomicI64,
    /// Undock keys X4 (or the scope) refused.
    pub keys_refused: AtomicI64,
    /// Undock keys while a conversation runs.
    pub keys_busy: AtomicI64,
    /// Rows dropped because the ring was full (reset by the take).
    pub rows_dropped: AtomicI64,
}

impl Counts {
    /// All zero.
    pub const fn new() -> Self {
        Self {
            applied: AtomicI64::new(0),
            held: AtomicI64::new(0),
            refused: AtomicI64::new(0),
            passed: AtomicI64::new(0),
            cameras_back: AtomicI64::new(0),
            taken_off: AtomicI64::new(0),
            kept: AtomicI64::new(0),
            board_noted: AtomicI64::new(0),
            board_done: AtomicI64::new(0),
            board_gone: AtomicI64::new(0),
            keys: AtomicI64::new(0),
            keys_moved: AtomicI64::new(0),
            keys_none: AtomicI64::new(0),
            keys_refused: AtomicI64::new(0),
            keys_busy: AtomicI64::new(0),
            rows_dropped: AtomicI64::new(0),
        }
    }
}

/// X4's functions the module calls (set at arming from the image; C tests set their own).
#[repr(C)]
pub struct Functions {
    /// Tests: in place of X4's teleport handler (ptele_original; NULL: X4's own).
    pub original: Cell<Option<HandlerFn>>,
    /// X4's room handler: the player into the room at the place (ptele_room_handler).
    pub room_handler: Cell<Option<RoomFn>>,
    /// X4's camera setter (ptele_set_camera).
    pub set_camera: Cell<Option<SetCameraFn>>,
    /// Tests: in place of the room's accepts_teleport answer (ptele_room_ok_test).
    pub room_ok_test: Cell<Option<RoomOkFn>>,
    /// X4's TeleportTo (ptele_teleport_to).
    pub teleport_to: Cell<Option<TeleportToFn>>,
    /// X4's may-teleport test (ptele_may).
    pub may: Cell<Option<MayFn>>,
    /// The UI's notice of an action (ptele_notice).
    pub notice: Cell<Option<NoticeFn>>,
}

/// The probe's rows (written by the handler inside the step, taken by the frame between steps).
#[repr(C)]
pub struct Rows {
    /// The ring of rows, each NUL-terminated.
    pub ring: [Cell<[u8; ROW]>; ROWS],
    /// Rows in the ring.
    pub count: Cell<u32>,
    /// The text the last take answered (C's static out of ptele_take_rows).
    pub taken: Cell<[u8; TAKEN]>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's functions and the tests' stand-ins.
    pub functions: Functions,
    /// Armed (the UI thread at arming; read by pilot_native, pilot_stock, ui_compslot).
    pub armed: Cell<i32>,
    /// native_gate_teleport_room_entry, set at the arming.
    pub room_entry: Cell<i32>,
    /// U::Player's teleport entry points at ours.
    pub installed: Cell<i32>,
    /// Pins checked: 0 not yet, 1 matched, -1 failed (C tests reset it).
    pub pins_checked: Cell<i32>,
    /// The slot whose player X4 took (the status row).
    pub failed_slot: Cell<u32>,
    /// Guest who requested the local ship menu, zero when none.
    pub picker_slot: Cell<u32>,
    /// Session tick of the local request.
    pub picker_tick: Cell<u64>,
    /// "off", "armed", "live", "released", "failed", "entry_left" or "left" (the status row).
    pub stage: Cell<CText>,
    /// The first failure's reason, "-" none.
    pub why: Cell<CText>,
    /// Every applied move and board folded (FNV-1a from "PTLEPORT"; the handler and the board, inside the step).
    pub digest: Cell<u64>,
    /// The counters.
    pub counts: Counts,
    /// Per slot (index = slot number, 0 and 1 unused).
    pub slots: [TeleportSlot; PLAYER_SLOTS + 1],
    /// The probe's rows.
    pub rows: Rows,
}

/// The one state.
pub static STATE: State = State {
    functions: Functions {
        original: Cell::new(None),
        room_handler: Cell::new(None),
        set_camera: Cell::new(None),
        room_ok_test: Cell::new(None),
        teleport_to: Cell::new(None),
        may: Cell::new(None),
        notice: Cell::new(None),
    },
    armed: Cell::new(0),
    room_entry: Cell::new(0),
    installed: Cell::new(0),
    pins_checked: Cell::new(0),
    failed_slot: Cell::new(0),
    picker_slot: Cell::new(0),
    picker_tick: Cell::new(0),
    stage: Cell::new(CText::of(c"off")),
    why: Cell::new(CText::of(c"-")),
    digest: Cell::new(DIGEST_DOMAIN),
    counts: Counts::new(),
    slots: [const { TeleportSlot::new() }; PLAYER_SLOTS + 1],
    rows: Rows {
        ring: [const { Cell::new([0; ROW]) }; ROWS],
        count: Cell::new(0),
        taken: Cell::new([0; TAKEN]),
    },
};
