//! What UI frames keeps: the configuration (before the start), the pass's state and counters and the measurement
//! (frame thread; the status row reads and resets the window on the UI thread, as C).
use core::ffi::c_char;
use core::sync::atomic::AtomicI32;

use x4::{Address, CText, Cell};

use super::c_api::Functions;
use super::types::ENTRY_BYTES;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The mode: 0 off, 1 on, 2 observe (set before the start).
    pub mode: Cell<i32>,
    /// The pins: 0 not checked, 1 fine, -1 refused.
    pub pins_checked: Cell<i32>,
    /// The map part is off for good after a fault.
    pub map_off: Cell<i32>,
    /// Inside an extra frame's UI pass (gate.ui_frames_extra; interlocked).
    pub extra: AtomicI32,
    /// The stage: "off", "armed", "observe", "running", "stopped", "failed".
    pub stage: Cell<CText>,
    /// Why it failed first, or "-".
    pub why: Cell<CText>,
    /// The text `why` points at after a map fault.
    pub why_text: Cell<[c_char; 48]>,
    /// Extra frames seen while on.
    pub frames: Cell<u64>,
    /// Passes run.
    pub passes: Cell<u64>,
    /// Extra frames skipped: no fullscreen menu and no map.
    pub skip_menu: Cell<u64>,
    /// Extra frames skipped: a join catching up.
    pub skip_join: Cell<u64>,
    /// UI parts skipped: no object or no Move.
    pub skip_ui: Cell<u64>,
    /// Extra frames skipped: no valid read bank.
    pub skip_state: Cell<u64>,
    /// UI passes run.
    pub ui_calls: Cell<u64>,
    /// Their microseconds, summed.
    pub ui_us_sum: Cell<u64>,
    /// Their microseconds, the longest.
    pub ui_us_max: Cell<u64>,
    /// UI parts skipped: over a midstep's budget.
    pub skip_budget: Cell<u64>,
    /// A UI pass's estimated microseconds (a running mean, 7/8 old).
    pub ui_est_us: Cell<u64>,
    /// UI passes in midsteps.
    pub mid_ui: Cell<u64>,
    /// UI passes in render-only frames.
    pub render_ui: Cell<u64>,
    /// Holomap Moves run.
    pub maps: Cell<u64>,
    /// Holomap Moves skipped (unreadable, or nothing to do).
    pub map_skips: Cell<u64>,
    /// View bank refills run.
    pub refills: Cell<u64>,
    /// Faults in the map part.
    pub map_faults: Cell<u64>,
    /// The map parts' microseconds, summed.
    pub map_us_sum: Cell<u64>,
    /// Render stream steps the passes drew.
    pub rng_steps: Cell<u64>,
    /// Passes whose render stream steps are unknown.
    pub rng_unknown: Cell<u64>,
    /// Steps with a fullscreen menu shown.
    pub menu_steps: Cell<u64>,
    /// Extra frames inside a UI pass (a nested pass: the stop).
    pub nested: Cell<u64>,
    /// Map frames measured, per frame kind (step, render, midstep).
    pub map_frames: Cell<[u64; 3]>,
    /// Map frames whose drawn entry moved, per frame kind.
    pub map_moved: Cell<[u64; 3]>,
    /// The picture's age summed (us), per frame kind.
    pub age_sum_us: Cell<[u64; 3]>,
    /// The picture's age at most (us), per frame kind.
    pub age_max_us: Cell<[u64; 3]>,
    /// The status window's measured frames.
    pub win_frames: Cell<u64>,
    /// The status window's moved frames.
    pub win_moved: Cell<u64>,
    /// The status window's UI runs.
    pub win_ui: Cell<u64>,
    /// The status window's ages summed (us).
    pub win_age_sum_us: Cell<u64>,
    /// The status window's start (QPC ticks; 0 none yet).
    pub win_start: Cell<i64>,
    /// The last admitted step's start (QPC ticks).
    pub step_at: Cell<i64>,
    /// The map's last refill (QPC ticks).
    pub map_at: Cell<i64>,
    /// The last map part's display offset.
    pub s_last: Cell<f64>,
    /// The camera last measured.
    pub seen_camera: Cell<Address>,
    /// Its drawn entry last measured.
    pub seen_entry: Cell<[u8; ENTRY_BYTES]>,
    /// The seen camera and entry are valid.
    pub seen_valid: Cell<i32>,
    /// X4's functions (resolved at the first frame; tests put their own in).
    pub functions: Cell<Functions>,
}

/// The one state.
pub static STATE: State = State {
    mode: Cell::new(0),
    pins_checked: Cell::new(0),
    map_off: Cell::new(0),
    extra: AtomicI32::new(0),
    stage: Cell::new(CText::of(c"off")),
    why: Cell::new(CText::of(c"-")),
    why_text: Cell::new([0; 48]),
    frames: Cell::new(0),
    passes: Cell::new(0),
    skip_menu: Cell::new(0),
    skip_join: Cell::new(0),
    skip_ui: Cell::new(0),
    skip_state: Cell::new(0),
    ui_calls: Cell::new(0),
    ui_us_sum: Cell::new(0),
    ui_us_max: Cell::new(0),
    skip_budget: Cell::new(0),
    ui_est_us: Cell::new(0),
    mid_ui: Cell::new(0),
    render_ui: Cell::new(0),
    maps: Cell::new(0),
    map_skips: Cell::new(0),
    refills: Cell::new(0),
    map_faults: Cell::new(0),
    map_us_sum: Cell::new(0),
    rng_steps: Cell::new(0),
    rng_unknown: Cell::new(0),
    menu_steps: Cell::new(0),
    nested: Cell::new(0),
    map_frames: Cell::new([0; 3]),
    map_moved: Cell::new([0; 3]),
    age_sum_us: Cell::new([0; 3]),
    age_max_us: Cell::new([0; 3]),
    win_frames: Cell::new(0),
    win_moved: Cell::new(0),
    win_ui: Cell::new(0),
    win_age_sum_us: Cell::new(0),
    win_start: Cell::new(0),
    step_at: Cell::new(0),
    map_at: Cell::new(0),
    s_last: Cell::new(0.0),
    seen_camera: Cell::new(Address::NULL),
    seen_entry: Cell::new([0; ENTRY_BYTES]),
    seen_valid: Cell::new(0),
    functions: Cell::new(Functions { menu_shown: None, holomap_move: None, refill: None }),
};
