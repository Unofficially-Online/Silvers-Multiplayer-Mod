//! Own predict's state: the pose blocks slot 10 swaps in, the feel rules, the arming, the joins other modules
//! set, the slots' records, the open swaps and the present / follow counters. The kept C parts write most of it
//! through the state getters (c_api.rs); the histogram edges and the open swaps' X4 words stay C (c_shared.h).
use core::ffi::{c_int, c_uint};
use core::sync::atomic::AtomicI64;

use x4::{Address, CText, Cell};

use super::c_api::{DisplayOffset, PILOT_SLOTS, SolverPath, ThrottlePath};
use super::slot::Slot;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Slot 10: the pose blocks swapped in this call, per slot (MoveWorker only). FIRST field: C aligns it to 16
    /// bytes, as the State is.
    pub blocks: Cell<[[f32; 32]; PILOT_SLOTS]>,
    /// native_gate_own_predict_stop: 1 on (the UI thread before the arming).
    pub stop_rule: Cell<i32>,
    /// native_gate_own_predict_turns: 1 on.
    pub turns_rule: Cell<i32>,
    /// native_gate_own_predict_zones: 1 on.
    pub zones_rule: Cell<i32>,
    /// native_gate_own_predict_smooth: 1 on.
    pub smooth_rule: Cell<i32>,
    /// Ease small corrections across interpolated frames.
    pub ramp_rule: Cell<i32>,
    /// Lead, suppress, or fit a separate model while flying a spacesuit.
    pub suit_mode: Cell<i32>,
    /// The arming and the frame (the frame thread; read everywhere).
    pub arming: Arming,
    /// The hooks render_frames, own_throttle and own_solver set, and the solver's counters.
    pub joins: Joins,
    /// The session's step a run's first step follows (0: every step as long as now); the step sets it (frame
    /// thread).
    pub run_from: Cell<u64>,
    /// Per slot: the frame thread writes in slot 6; slot 10 on the same thread reads.
    pub slots: Cell<[Slot; PILOT_SLOTS]>,
    /// Slot 10's open swaps.
    pub open: Open,
    /// Present's counters.
    pub present: PresentCounts,
    /// The camera's view bank following the presented own ship (render_display's rdisp_follow_enter).
    pub follow: FollowCounts,
    /// The HUD's swaps (presentation/ui/own_predict_hud.h's status row reads them).
    pub hud: HudCounts,
    /// Slot 10's display offsets of the step, for the HUD's mean.
    pub offset: OffsetMean,
}

/// The arming and the frame (C's opred_mode .. opred_failures).
#[repr(C)]
pub struct Arming {
    /// OPRED_OFF, _OBSERVE, _PRESENT or _SWAP.
    pub mode: Cell<c_int>,
    /// Armed.
    pub armed: Cell<c_int>,
    /// The other stock slots' ships too.
    pub others: Cell<c_int>,
    /// The lead's cap (steps).
    pub cap: Cell<c_uint>,
    /// The correction's time constant (ms).
    pub tau_ms: Cell<c_uint>,
    /// The horizon (steps).
    pub horizon: Cell<c_uint>,
    /// Frames run.
    pub frames: Cell<u64>,
    /// The last frame's step.
    pub last_tick: Cell<u64>,
    /// What the module does now, for the status row.
    pub stage: Cell<CText>,
    /// Failures (Interlocked).
    pub failures: AtomicI64,
}

/// The joins other modules set (C's opred_display_offset .. opred_solver_switches).
#[repr(C)]
pub struct Joins {
    /// render_frames: the display time of this slot 10 relative to the step, in steps.
    pub display_offset: Cell<Option<DisplayOffset>>,
    /// own_throttle: the own slot's smoothed throttle path from its pending records.
    pub throttle_path: Cell<Option<ThrottlePath>>,
    /// own_solver 'present': the own ship's poses by X4's own flight on a private copy.
    pub solver_path: Cell<Option<SolverPath>>,
    /// Steps drawn by the solver.
    pub solver_drawn: Cell<u64>,
    /// Changes between the solver and the models.
    pub solver_switches: Cell<u64>,
}

/// Slot 10's open swaps (C's opred_open_saved, opred_open_object, opred_open; the X4 words stay C).
#[repr(C)]
pub struct Open {
    /// The pose block X4 held, per slot.
    pub saved: Cell<[Address; PILOT_SLOTS]>,
    /// The object swapped, per slot.
    pub object: Cell<[Address; PILOT_SLOTS]>,
    /// Swaps open.
    pub count: Cell<c_int>,
}

/// Present's counters (C's opred_present_*).
#[repr(C)]
pub struct PresentCounts {
    /// Calls skipped while this client is a joiner catching up.
    pub catchup: Cell<u64>,
    /// Calls.
    pub calls: Cell<u64>,
    /// Swaps applied.
    pub applied: Cell<u64>,
    /// Swaps put back.
    pub restored: Cell<u64>,
    /// Swaps lost.
    pub lost: Cell<u64>,
    /// Swaps refused.
    pub refused: Cell<u64>,
    /// Stale predictions.
    pub stale: Cell<u64>,
    /// The previous step's prediction drawn.
    pub previous: Cell<u64>,
    /// Calls on another thread.
    pub thread: Cell<u64>,
}

/// The view bank follow's counters (C's opred_follow_*).
#[repr(C)]
pub struct FollowCounts {
    /// Bank written and put back.
    pub written: Cell<u64>,
    /// ... put back.
    pub restored: Cell<u64>,
    /// Eye put back (render-only frames).
    pub eye: Cell<u64>,
    /// Skipped: stage 2/3 wrote the bank.
    pub rdisp: Cell<u64>,
    /// Swapped ship not in the camera's chain.
    pub outside: Cell<u64>,
    /// Parent differs.
    pub parent: Cell<u64>,
    /// No table.
    pub table: Cell<u64>,
    /// View blocks cached before slot 10.
    pub cached: Cell<u64>,
    /// X4 made the bank anew in the call.
    pub replaced: Cell<u64>,
}

/// The HUD's swap counters (C's opred_hud_*).
#[repr(C)]
pub struct HudCounts {
    /// Swaps at this tick's display.
    pub exact: Cell<u64>,
    /// Swaps before this tick's frame: the previous display advanced one step.
    pub provisional: Cell<u64>,
    /// Stale predictions.
    pub stale: Cell<u64>,
    /// Swaps refused.
    pub refused: Cell<u64>,
}

/// The display offsets slot 10 drew with during a step, and their mean over steps (C's opred_offset_*).
#[repr(C)]
pub struct OffsetMean {
    /// The step being summed.
    pub tick: Cell<u64>,
    /// Its offsets' sum.
    pub sum: Cell<f64>,
    /// The mean the HUD aims at.
    pub mean: Cell<f64>,
    /// Its offsets counted.
    pub count: Cell<c_uint>,
}

/// The one state.
pub static STATE: State = State {
    blocks: Cell::new([[0.0; 32]; PILOT_SLOTS]),
    stop_rule: Cell::new(1),
    turns_rule: Cell::new(1),
    zones_rule: Cell::new(1),
    smooth_rule: Cell::new(1),
    ramp_rule: Cell::new(1),
    suit_mode: Cell::new(0),
    arming: Arming {
        mode: Cell::new(0),
        armed: Cell::new(0),
        others: Cell::new(0),
        cap: Cell::new(0),
        tau_ms: Cell::new(0),
        horizon: Cell::new(0),
        frames: Cell::new(0),
        last_tick: Cell::new(0),
        stage: Cell::new(CText::of(c"off")),
        failures: AtomicI64::new(0),
    },
    joins: Joins {
        display_offset: Cell::new(None),
        throttle_path: Cell::new(None),
        solver_path: Cell::new(None),
        solver_drawn: Cell::new(0),
        solver_switches: Cell::new(0),
    },
    run_from: Cell::new(0),
    slots: Cell::new([Slot::ZERO; PILOT_SLOTS]),
    open: Open {
        saved: Cell::new([Address::NULL; PILOT_SLOTS]),
        object: Cell::new([Address::NULL; PILOT_SLOTS]),
        count: Cell::new(0),
    },
    present: PresentCounts {
        catchup: Cell::new(0),
        calls: Cell::new(0),
        applied: Cell::new(0),
        restored: Cell::new(0),
        lost: Cell::new(0),
        refused: Cell::new(0),
        stale: Cell::new(0),
        previous: Cell::new(0),
        thread: Cell::new(0),
    },
    follow: FollowCounts {
        written: Cell::new(0),
        restored: Cell::new(0),
        eye: Cell::new(0),
        rdisp: Cell::new(0),
        outside: Cell::new(0),
        parent: Cell::new(0),
        table: Cell::new(0),
        cached: Cell::new(0),
        replaced: Cell::new(0),
    },
    hud: HudCounts {
        exact: Cell::new(0),
        provisional: Cell::new(0),
        stale: Cell::new(0),
        refused: Cell::new(0),
    },
    offset: OffsetMean { tick: Cell::new(0), sum: Cell::new(0.0), mean: Cell::new(0.0), count: Cell::new(0) },
};
