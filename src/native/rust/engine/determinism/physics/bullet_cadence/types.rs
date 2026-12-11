//! The module's modes, the site's two words and its records (C's bullet_cadence/types.h).
use x4::Cell;
use x4::data::bullet;

/// What the module does (C's BULLET_CADENCE_OFF / _EVERY / _OBSERVE; bullet_cadence_mode keeps any int).
pub mod mode {
    /// Not armed (C's BULLET_CADENCE_OFF).
    pub const OFF: i32 = 0;
    /// The site holds our jmp: every bullet is tested every frame (C's BULLET_CADENCE_EVERY).
    pub const EVERY: i32 = 1;
    /// The site keeps X4's jne; only the counters run (C's BULLET_CADENCE_OBSERVE).
    pub const OBSERVE: i32 = 2;
}

/// X4's `jne rel8 +0x33` at the site as a little-endian word, bytes 75 33 (C's BULLET_CADENCE_ORIGINAL).
pub const ORIGINAL: u16 = 0x3375;
/// Our `jmp rel8 +0x33`, bytes eb 33: the same target, always taken (C's BULLET_CADENCE_PATCHED).
pub const PATCHED: u16 = 0x33eb;
/// Bytes of UpdateFlight's scheduling block the pin covers (C's BULLET_CADENCE_BLOCK_SIZE).
pub const BLOCK_BYTES: usize = bullet::proposed::pin::UPDATE_FLIGHT_SCHEDULE_BLOCK.size as usize;
/// Counter rows: [0] fixture-gun bullets, [1] every other bullet.
pub const KINDS: usize = 2;

/// One row of hit-test counters (C's bullet_cadence_counts): written by the MoveWorkers, plain as in C.
#[repr(C)]
pub struct Counts {
    /// Move calls of a sampled bullet.
    pub moves: Cell<u64>,
    /// Moves that ran a hit test (due, and stamped this frame as the last test).
    pub tested: Cell<u64>,
    /// Tests whose next test is due in the same frame.
    pub same_frame: Cell<u64>,
    /// Tests whose next test waits for a later frame.
    pub later: Cell<u64>,
}
x4::cell_struct!(Counts { moves, tested, same_frame, later });

impl Counts {
    /// A row before any count (C's zero-initialised element).
    pub const fn zero() -> Self {
        Self { moves: Cell::new(0), tested: Cell::new(0), same_frame: Cell::new(0), later: Cell::new(0) }
    }

    /// Every counter to 0 (C's memset of the row).
    pub fn clear(&self) {
        self.moves.set(0);
        self.tested.set(0);
        self.same_frame.set(0);
        self.later.set(0);
    }
}

/// The bullet module's sample around one Move (C's bullet_cadence_sample, owned by bullet.h): taken before X4's
/// Move, read after it, on the MoveWorker's stack.
#[repr(C)]
pub struct Sample {
    /// The frame's game time of this thread.
    pub now: Cell<f64>,
    /// The bullet's next hit-test time before the Move.
    pub next: Cell<f64>,
    /// The bullet's last hit-test time before the Move.
    pub last: Cell<f64>,
    /// 1 when the three were read.
    pub valid: Cell<u32>,
}
x4::cell_struct!(Sample { now, next, last, valid });
