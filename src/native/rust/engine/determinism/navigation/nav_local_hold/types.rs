//! Nav local hold's own numbers: the page layout, the entry's states, the row limits, the hold's phases and
//! the original's test as read before it runs.
use core::ffi::c_void;

use x4::CText;

/// The stub's offset on our page: the jump to the hook (C's NRW_STUB).
pub const STUB: usize = 0x00;
/// The trampoline's offset on our page: X4's first instruction, then on into X4 (C's NRW_TRAMP).
pub const TRAMPOLINE: usize = 0x20;
/// Bytes of our code at the page's start: the stub, then the trampoline (C's NRW_CODE).
pub const CODE: usize = 0x40;
/// Bytes of our page, int3 past the code (C's page of 0x1000).
pub const PAGE: usize = 0x1000;
/// Bytes of X4's entry our jump replaces: its first instruction (C's nrw_original).
pub const HEAD: usize = 5;
/// `jmp rel32`, our jump at X4's entry.
pub const JUMP_OPCODE: u8 = 0xe9;
/// `jmp [rip+0]`, the stub's and the trampoline's jumps; the 8-byte target follows.
pub const ABSOLUTE_JUMP_HEAD: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
/// Bytes of `jmp [rip+0]` with its target.
pub const ABSOLUTE_JUMP: usize = 14;
/// `int3`, what fills our page around the code.
pub const INT3: u8 = 0xcc;
/// Room kept inside the rel32 range at either end when a page is taken (C's nrw_reach).
pub const REACH_MARGIN: i64 = 0x2000;
/// Tries of the switch, each with every other thread frozen.
pub const SWITCH_ATTEMPTS: u32 = 200;

/// X4's RefreshFromPathingState as the trampoline runs it (C's nrw_fn).
pub type RefreshFn = extern "C" fn(*mut c_void, *mut c_void, *mut c_void, *mut c_void) -> u64;

/// The Linear flight model's step: the model, its pose, the step's dt and the time its caller supplies (C's
/// nlh_step_fn).
pub type StepFn = extern "C" fn(*mut c_void, *const c_void, f32, f64);

x4::c_enum! {
    /// What X4's entry holds (C's nrw_state).
    pub Entry: i32 {
        /// X4's own first instruction.
        X4 = 0,
        /// Our jump to the page's stub.
        OURS = 1,
        /// Anything else.
        OTHER = -1
    }
}
/// The (owner, caller) pairs that get a row of the hold (C's NLH_ROWS).
pub const ROWS: usize = 32;
/// X4 frames in a row's frames= (C's NRW_FRAMES).
pub const FRAMES: usize = 14;
/// Bytes of the hold's rows kept for the probe (C's sizeof nlh_text).
pub const TEXT_BYTES: usize = ROWS * 640;
/// Bytes of one frames= text (C's `char frames[NRW_FRAMES * 12 + 4]`).
pub const FRAMES_BYTES: usize = FRAMES * 12 + 4;
/// Bytes of one row the hold writes (C's `char row[600]`).
pub const ROW_BYTES: usize = 600;
/// The phases the hold counts (C's nlh_scopes).
pub const SCOPES: usize = 5;
/// What the probe's rows leave out at their start: the log's prefix (C's `prefix` in nlh_hold).
pub const LOG_PREFIX: &str = "[X4LAN] NATIVE_GATE ";

x4::c_enum! {
    /// Which of this client's own phases the calling thread is in (C's NLH_*).
    pub Scope: u32 {
        /// None of them, or another thread.
        NONE = 0,
        /// A UI move (uirep_ui_depth).
        UI = 1,
        /// A replayed UI dispatch (uirep_dispatch_depth).
        DISPATCH = 2,
        /// A presentation's scope (pres_open).
        PRESENT = 3,
        /// The render pass in its slot (render_rng_in_slot).
        RENDER = 4,
        /// A client-only view call (rid_scope_thread).
        VIEW = 5
    }
}

/// The phases' names in rows, by phase (C's nlh_scope_names).
pub const SCOPE_NAMES: [CText; 6] = [
    CText::of(c"-"),
    CText::of(c"ui"),
    CText::of(c"dispatch"),
    CText::of(c"present"),
    CText::of(c"render"),
    CText::of(c"view"),
];

/// What the original's test sees before it runs (C's nrw_before): the controller's stamp, cursor, owner.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Before {
    /// 1: the controller was read.
    pub ok: i32,
    /// 1: the original would refresh (now past the stamp, the selector not the cursor).
    pub refresh: i32,
    /// 1: the calling thread has its game time.
    pub have_now: i32,
    /// The calling thread's game time.
    pub now: f64,
    /// The time of the controller's last refresh.
    pub stamp: f64,
    /// The pathing-state bank the navigation controllers read now.
    pub sel: u32,
    /// The bank the controller last refreshed from.
    pub cursor: u32,
    /// The controller's owner's runtime ID (0: no owner).
    pub owner: u64,
}

impl Before {
    /// The controller was read and the original would refresh it.
    pub fn would_refresh(&self) -> bool {
        self.ok != 0 && self.refresh != 0
    }
}
