//! What pilot predict keeps (state.h). Armed and run on the UI thread (gate.pilot_predict, slot 6's frame); slot 10
//! on the MoveWorker (present.h, kept C) reads the slots' hand-over and clears it; hit_native, adaptive and
//! own_predict read the slots and `armed`. The parts still in C use these fields under their C names through the
//! shell. The present mode's pins and slot 10's own state stay in C (present_state.h).
use x4::{AtomicI64, CText, Cell};

use super::types::{BUCKETS, SLOTS, Slot, mode};

/// The position errors' bucket edges, m (C's predict_pos_edges).
pub const POSITION_EDGES: [f64; BUCKETS - 1] = [0.01, 0.03, 0.1, 0.3, 1.0, 3.0, 10.0];
/// The angle errors' bucket edges, rad (C's predict_ang_edges).
pub const ANGLE_EDGES: [f64; BUCKETS - 1] = [1e-4, 3e-4, 1e-3, 3e-3, 1e-2, 3e-2, 1e-1];

/// The camera diagnostics of slot 6 (UI thread; arm clears them).
#[repr(C)]
pub struct Camera {
    /// Ticks the player camera was read.
    pub samples: Cell<u64>,
    /// Ticks its view-block cache was in use.
    pub cached: Cell<u64>,
    /// Ticks it was attached under this client's slot ship.
    pub on_ship: Cell<u64>,
    /// Ticks it could not be read.
    pub unreadable: Cell<u64>,
}

/// Pilot predict's state.
#[repr(C, align(16))]
pub struct State {
    /// Every player slot's prediction (UI thread; slot 10 clears `present_ready`).
    pub slots: Cell<[Slot; SLOTS]>,
    /// mode::OFF, OBSERVE or PRESENT (arm).
    pub mode: Cell<i32>,
    /// Armed (arm).
    pub armed: Cell<i32>,
    /// Steps ahead (arm).
    pub horizon: Cell<u32>,
    /// The display smoothing time constant, ms (arm).
    pub tau_ms: Cell<u32>,
    /// Frames run.
    pub frames: Cell<u64>,
    /// The last tick run.
    pub last_tick: Cell<u64>,
    /// Raw rows written.
    pub raw_rows: Cell<u64>,
    /// Frames refused (a tick out of order).
    pub failures: AtomicI64,
    /// Where the module stands, for the status row ("off" at the start).
    pub stage: Cell<CText>,
    /// The camera diagnostics.
    pub camera: Camera,
}

/// The one state.
pub static STATE: State = State {
    slots: Cell::new([Slot::ZERO; SLOTS]),
    mode: Cell::new(mode::OFF),
    armed: Cell::new(0),
    horizon: Cell::new(0),
    tau_ms: Cell::new(0),
    frames: Cell::new(0),
    last_tick: Cell::new(0),
    raw_rows: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"off")),
    camera: Camera {
        samples: Cell::new(0),
        cached: Cell::new(0),
        on_ship: Cell::new(0),
        unreadable: Cell::new(0),
    },
};
