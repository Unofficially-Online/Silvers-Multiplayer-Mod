//! What the display clock keeps. The frame's time on the MoveWorker in slot 10; the halves it writes for the main
//! thread's draw; the main thread's saved values; the patches (UI thread at arming); the counters.
use core::ffi::{c_int, c_uint};

use x4::patch::CodePage;
use x4::{Address, Cell};

use super::c_api::{DrawFn, GlowFn};
use super::types::{CALL_BYTES, PAGE_BYTES, SITES};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The display time of each half of the render lists (the MoveWorker writes, the main thread reads).
    pub half_d: Cell<[f64; 2]>,
    /// The frame count at which each half was written (0: never).
    pub half_frame: Cell<[u64; 2]>,
    /// The main thread's draws: what it was given and put back.
    pub main: Main,
    /// The call site's stub and the vtable swaps (UI thread at arming).
    pub patches: Patches,
    /// Tests: 1 on the main thread (NULL: the thread's id).
    pub main_test: Cell<Option<extern "C" fn() -> c_int>>,
    /// Tests: in place of SyncThreadGameTime.
    pub sync_test: Cell<Option<extern "C" fn()>>,
    /// Tests: the display offset in place of render_display's.
    pub offset_test: Cell<Option<extern "C" fn() -> f64>>,
    /// On (UI thread at arming).
    pub mode: Cell<c_int>,
    /// The frame's display time (the MoveWorker in slot 10).
    pub frame: Frame,
    /// Named draws per site.
    pub calls: Cell<[u64; SITES]>,
    /// Named draws given the frame's time, per site.
    pub given: Cell<[u64; SITES]>,
    /// The fx clock diagnostic is armed (it writes this; the effect draw counter reads it).
    pub fx_armed: Cell<c_int>,
}

/// The main thread's draw (main thread only).
#[repr(C)]
pub struct Main {
    /// The display time given last (-1: none yet).
    pub last: Cell<f64>,
    /// The thread's game time X4 had.
    pub saved: Cell<f64>,
    /// The display time given.
    pub given_d: Cell<f64>,
    /// X4's render delta.
    pub delta_saved: Cell<f32>,
    /// The thread's game time word given (NULL none).
    pub slot: Cell<Address>,
    /// Given and not yet put back.
    pub set: Cell<c_int>,
    /// Draws seen.
    pub draws: Cell<u64>,
    /// Draws given the half's time.
    pub given: Cell<u64>,
    /// X4's render delta was 0.
    pub x4_zero: Cell<u64>,
    /// Our render delta was 0.
    pub our_zero: Cell<u64>,
    /// Put back.
    pub restored: Cell<u64>,
}

/// The patches (UI thread at arming).
#[repr(C)]
pub struct Patches {
    /// Our stub's page, None before the first arming (never freed).
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// The call site's bytes as X4 had them.
    pub site_was: Cell<[u8; CALL_BYTES]>,
    /// The call site's bytes as we wrote them.
    pub site_now: Cell<[u8; CALL_BYTES]>,
    /// The call site goes through our stub.
    pub sites_installed: Cell<c_int>,
    /// X4's glow flicker draw (the vtable entry's value before ours).
    pub glow_original: Cell<Option<GlowFn>>,
    /// The glow entry is ours.
    pub glow_installed: Cell<c_int>,
    /// X4's effect draw.
    pub draw_original: Cell<Option<DrawFn>>,
    /// The effect draw slot's users (FXC_DRAW_USER_*).
    pub draw_users: Cell<c_uint>,
}

/// The frame's display time and its counters (the MoveWorker in slot 10).
#[repr(C)]
pub struct Frame {
    /// The thread's game time at the last step (-1: none).
    pub step_t: Cell<f64>,
    /// What the last step advanced (0 paused).
    pub dt: Cell<f64>,
    /// The last frame's display time (-1: none).
    pub last: Cell<f64>,
    /// This frame's thread time.
    pub t: Cell<f64>,
    /// This frame's display time.
    pub d: Cell<f64>,
    /// This frame's display offset (steps).
    pub s: Cell<f64>,
    /// The session step of `step_t`.
    pub step_tick: Cell<u64>,
    /// Inside slot 10 with a display time.
    pub valid: Cell<c_int>,
    /// Frames.
    pub frames: Cell<u64>,
    /// Frames whose time moved.
    pub moved: Cell<u64>,
    /// Frames whose time stood.
    pub still: Cell<u64>,
    /// Frames held from going back.
    pub back: Cell<u64>,
    /// Frames clamped to one step.
    pub clamped: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    half_d: Cell::new([0.0; 2]),
    half_frame: Cell::new([0; 2]),
    main: Main {
        last: Cell::new(-1.0),
        saved: Cell::new(0.0),
        given_d: Cell::new(0.0),
        delta_saved: Cell::new(0.0),
        slot: Cell::new(Address::NULL),
        set: Cell::new(0),
        draws: Cell::new(0),
        given: Cell::new(0),
        x4_zero: Cell::new(0),
        our_zero: Cell::new(0),
        restored: Cell::new(0),
    },
    patches: Patches {
        page: Cell::new(None),
        site_was: Cell::new([0; CALL_BYTES]),
        site_now: Cell::new([0; CALL_BYTES]),
        sites_installed: Cell::new(0),
        glow_original: Cell::new(None),
        glow_installed: Cell::new(0),
        draw_original: Cell::new(None),
        draw_users: Cell::new(0),
    },
    main_test: Cell::new(None),
    sync_test: Cell::new(None),
    offset_test: Cell::new(None),
    mode: Cell::new(0),
    frame: Frame {
        step_t: Cell::new(-1.0),
        dt: Cell::new(0.0),
        last: Cell::new(-1.0),
        t: Cell::new(0.0),
        d: Cell::new(0.0),
        s: Cell::new(0.0),
        step_tick: Cell::new(0),
        valid: Cell::new(0),
        frames: Cell::new(0),
        moved: Cell::new(0),
        still: Cell::new(0),
        back: Cell::new(0),
        clamped: Cell::new(0),
    },
    calls: Cell::new([0; SITES]),
    given: Cell::new([0; SITES]),
    fx_armed: Cell::new(0),
};
