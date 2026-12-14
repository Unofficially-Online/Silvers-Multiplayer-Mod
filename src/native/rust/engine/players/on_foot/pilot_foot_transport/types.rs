//! Foot transport's own numbers: the noted travels, the near page's stub, the slots, the transform and X4's
//! function types.
use x4::Cell;
use x4::c::void;

/// Where the carry call's stub sits on pilot_slots' page, after the UI holds' (0xf00, 0xf20) (PFTR_CARRY_STUB).
pub const CARRY_STUB: u32 = 0xf40;
/// Noted travels kept at most; when all are taken, the oldest goes (PFTR_WAITS).
pub const WAITS: usize = 8;
/// A noted travel whose event never came is forgotten after this many ticks (PFTR_WAIT_TICKS).
pub const WAIT_TICKS: u64 = 900;
/// The last slot (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const LAST_SLOT: u32 = 8;
/// The floats of a transform (a PosRot: the translation, then three rows; X4's matrix).
pub const MATRIX_FLOATS: usize = 16;
/// How far up the parent chain a room search climbs at most (pftr_room_of's depth limit).
pub const CLIMB_LIMIT: u32 = 32;

/// X4's event dispatch: (event, listener, target, time) (pftr_dispatch_fn).
pub type DispatchFn = extern "C" fn(*mut void, *mut void, *mut void, f64);
/// X4's carry of who stands on the source transporter: (container, out, from, from connection, to, to connection,
/// entity, time) (pftr_carry_fn).
pub type CarryFn =
    extern "C" fn(*mut void, *mut void, *mut void, *mut void, *mut void, *mut void, *mut void, f64);
/// X4's transform of a component at its connection: (component, out PosRot, connection, time, 1, 1, NULL)
/// (pftr_connection_fn).
pub type ConnectionFn = extern "C" fn(*mut void, *mut f32, *mut void, f64, u8, u8, *mut void);
/// X4's GetTransformRelativeTo: (component, inout PosRot, time, space, flag) (pftr_relative_fn).
pub type RelativeFn = extern "C" fn(*mut void, *mut f32, f64, *mut void, u8);
/// X4's room change of an entity at an offset: (self, target, time, room, place, 1, 1) (pilot_foot_body's
/// pfbody_room_fn).
pub type RoomFn = extern "C" fn(*mut void, *mut void, f64, *mut void, *mut void, u8, u8);

/// A 16-byte aligned transform, as C's `__attribute__((aligned(16))) float m[16]` (X4 stores it with SSE).
#[repr(C, align(16))]
pub struct Matrix {
    /// The sixteen floats.
    pub m: [f32; MATRIX_FLOATS],
}

impl Matrix {
    /// The identity PosRot: zero translation, three unit rows (pftr_identity).
    pub const fn identity() -> Self {
        let mut m = [0.0f32; MATRIX_FLOATS];
        m[4] = 1.0;
        m[9] = 1.0;
        m[14] = 1.0;
        Self { m }
    }
}

/// One noted travel: the slot, the target's runtime ID, the tick it was noted at (C: pftr_wait). Written at the
/// apply (UI thread), taken in the dispatch (main thread), field by field as C does.
#[repr(C)]
pub struct Wait {
    /// The slot that travels (0: the record is free).
    pub slot: Cell<u32>,
    /// The target's runtime ID.
    pub to: Cell<u64>,
    /// The tick it was noted at (stats.issued).
    pub tick: Cell<u64>,
}
x4::cell_struct!(Wait { slot, to, tick });

impl Wait {
    /// A free record (a static's initial value).
    pub const fn new() -> Self {
        Self { slot: Cell::new(0), to: Cell::new(0), tick: Cell::new(0) }
    }

    /// Zero every field (C's memset of pftr_waits at install).
    pub fn clear(&self) {
        self.slot.set(0);
        self.to.set(0);
        self.tick.set(0);
    }

    /// Whether the record has outlived the wait at tick `issued` (`tick + PFTR_WAIT_TICKS < stats.issued`, C's
    /// unsigned wrap).
    pub fn stale(&self, issued: u64) -> bool {
        self.tick.get().wrapping_add(WAIT_TICKS) < issued
    }
}
