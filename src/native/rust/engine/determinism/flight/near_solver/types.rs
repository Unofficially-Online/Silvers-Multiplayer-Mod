//! The places of the ships whose solver blocks are copied, their poses and the poses flown ahead (C's nsolv_ship),
//! and the limits.
use x4::{Address, AtomicI64, AtomicU64, Cell};

use super::super::own_solver::Pose;

/// Ships copied at most (C's NSOLV_SHIPS).
pub const SHIPS: usize = 16;
/// Steps of poses kept per ship (C's NSOLV_RING).
pub const RING: usize = 32;
/// Steps flown ahead (C's NSOLV_AHEAD).
pub const AHEAD: u64 = 10;
/// Horizons compared (C's NSOLV_KINDS).
pub const KINDS: usize = 3;
/// The horizons, in steps (C's nsolv_h).
pub const HORIZONS: [u64; KINDS] = [5, 7, AHEAD];
/// Solver states: the work state, then two per ship (C's 1 + 2 * NSOLV_SHIPS).
pub const STATES: usize = 1 + 2 * SHIPS;
/// The stub page's bytes (own_solver's page).
pub const PAGE: usize = 4096;
/// The bytes of the stub filled with int3 before the jump.
pub const STUB_FILL: u32 = 64;
/// A ship's speed that moved more than this between two steps was placed elsewhere.
pub const JUMP: f64 = 500.0;
/// Room a ship's part of the frame row needs.
pub const SHIP_ROOM: usize = 400;
/// The frame row's least capacity.
pub const FRAME_ROOM: usize = 512;

/// A pose kept at its step (UI thread).
#[repr(C)]
pub struct PoseAt {
    /// The step.
    pub tick: Cell<u64>,
    /// X4's pose after it.
    pub pose: Cell<Pose>,
}
x4::cell_struct!(PoseAt { tick, pose });

/// The poses flown ahead from a step (our thread writes, the UI thread reads).
#[repr(C)]
pub struct Ahead {
    /// The step they were flown from; 0 while written (Interlocked).
    pub tick: AtomicI64,
    /// The poses at the horizons.
    pub pose: Cell<[Pose; KINDS]>,
}
x4::cell_struct!(Ahead { tick, pose });

/// A ship's place (C's nsolv_ship). The block is claimed by X4's workers (compare-and-swap), the ticks are
/// written by them, the poses and the poses ahead by the UI thread and our thread.
#[repr(C)]
pub struct Ship {
    /// The ship's solver block (C's void *volatile block).
    pub block: AtomicU64,
    /// The step of states[0], [1]; 0 while one is written (Interlocked).
    pub tick: [AtomicI64; 2],
    /// Its two states after X4's call, odd and even steps (C's osolv_state *).
    pub states: Cell<Address>,
    /// X4's poses by step.
    pub poses: [PoseAt; RING],
    /// The poses flown ahead, by the step they were flown from.
    pub ahead: [Ahead; RING],
}
x4::cell_struct!(Ship { block, tick, states, poses, ahead });

impl Ship {
    /// A free place.
    pub const fn free() -> Self {
        Self {
            block: AtomicU64::new(0),
            tick: [AtomicI64::new(0), AtomicI64::new(0)],
            states: Cell::new(Address::new(0)),
            poses: [const { PoseAt { tick: Cell::new(0), pose: Cell::new(super::super::own_solver::NO_POSE) } };
                RING],
            ahead: [const {
                Ahead { tick: AtomicI64::new(0), pose: Cell::new([super::super::own_solver::NO_POSE; KINDS]) }
            }; RING],
        }
    }
}
