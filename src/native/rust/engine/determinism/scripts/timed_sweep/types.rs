//! Timed sweep's modes, scopes, the observed row's record and the function types it calls.
use x4::c::{Opaque, c_int};

/// Off: X4's sweep untouched (C's TSW_OFF).
pub const MODE_OFF: c_int = 0;
/// On: a due sweep in a client's own scope is skipped (C's TSW_ON).
pub const MODE_ON: c_int = 1;
/// Observe: X4 sweeps as it does, the client-scope sweeps are rowed (C's TSW_OBSERVE).
pub const MODE_OBSERVE: c_int = 2;

/// The render's scope (C's TSW_BY_RENDER).
pub const BY_RENDER: c_int = 0;
/// The camera's scope (C's TSW_BY_CAMERA).
pub const BY_CAMERA: c_int = 1;
/// The UI's scope, view_points' slot 6 (C's TSW_BY_UI).
pub const BY_UI: c_int = 2;
/// The presentation's scope (C's TSW_BY_PRESENT).
pub const BY_PRESENT: c_int = 3;
/// The view's scope (C's TSW_BY_VIEW).
pub const BY_VIEW: c_int = 4;
/// A cache build on the UI thread (C's TSW_BY_CACHE).
pub const BY_CACHE: c_int = 5;
/// X4's main thread (C's TSW_BY_MAIN).
pub const BY_MAIN: c_int = 6;
/// Scopes counted (C's TSW_BY_N).
pub const BY_COUNT: usize = 7;
/// The scopes' names in the rows (C's tsw_by_names).
pub const BY_NAMES: [&str; BY_COUNT] = ["render", "camera", "ui", "present", "view", "cache", "main"];
/// The simulation's own read (C's -1 from tsw_scope).
pub const BY_SIMULATION: c_int = -1;

/// view_points' UI scopes (its enum; compared with C at start through c_api `constants`).
pub const UI_NONE: u32 = 0;
/// The presentation's UI scope (view_points' VIEW_UI_PRESENT).
pub const UI_PRESENT: u32 = 1;
/// The view's UI scope (view_points' VIEW_UI_VIEW).
pub const UI_VIEW: u32 = 2;
/// The render's UI scope (view_points' VIEW_UI_RENDER).
pub const UI_RENDER: u32 = 4;
/// The UI's own scope, slot 6 (view_points' VIEW_UI_SLOT6).
pub const UI_SLOT6: u32 = 5;
/// The camera's UI scope (view_points' VIEW_UI_CAMERA).
pub const UI_CAMERA: u32 = 6;

/// Rows the ring keeps (C's TSW_ROWS).
pub const ROWS: u64 = 4096;
/// The hash's start for one sweep (C's literal in tsw_dispatch).
pub const HASH_SEED: u64 = 0x51ed_270b_2c7a_5e1d;
/// The golden-ratio word of the mix (C's tsw_mix).
pub const MIX_WORD: u64 = 0x9e37_79b9_7f4a_7c15;
/// Decimals of the rows' times.
pub const TIME_DECIMALS: i32 = 6;

/// X4's sweep of one influence list (C's tsw_fn).
pub type SweepFn = extern "C" fn(Opaque);
/// Tests only: the caller's scope (C's tsw_scope_test).
pub type ScopeFn = extern "C" fn() -> c_int;

/// One observed sweep in a client's own scope (C's tsw_row_t; no padding).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct RingRow {
    /// The step it happened in.
    pub tick: u64,
    /// The list's next sweep time before.
    pub next: f64,
    /// The clock's time.
    pub now: f64,
    /// The list's next sweep time after X4's sweep.
    pub after: f64,
    /// The scope (BY_*).
    pub by: u32,
    /// 1: X4 swept.
    pub swept: u32,
}

/// What a row index shows (C's three answers of tsw_row_text).
pub enum RowView {
    /// Past the last row: no text.
    Missing,
    /// Overwritten by newer rows.
    Evicted,
    /// The row as the ring holds it.
    Row(RingRow),
}
