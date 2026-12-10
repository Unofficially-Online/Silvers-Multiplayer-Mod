//! The gate sweep's constants, its crossing records and the table of X4's functions it calls (C's
//! gate_sweep/types.h).
use x4::c::{Opaque, c_int};
use x4::{Address, Cell};

/// The stop reason when an entry was lost (GSW_STOP_REASON).
pub const STOP_REASON: u32 = 229;
/// Crossing records (GSW_ENTRIES).
pub const ENTRIES: usize = 64;
/// Ticks between a noted crossing and its hand-over (GSW_DELAY).
pub const DELAY: u64 = 3;
/// The most ticks between two updates of a gate that still make a pair (GSW_GAP).
pub const GAP: u64 = 4;
/// A ship farther from a gate on any axis is not measured (GSW_NEAR).
pub const NEAR: f32 = 20000.0;
/// The ancestors a sector search climbs (C's depth < 24).
pub const SECTOR_DEPTH: u32 = 24;
/// The carriers a trigger's object is searched through (C's depth < 8).
pub const CARRIER_DEPTH: u32 = 8;

/// One gate and ship pair (C: gsw_entry, 72 bytes, its tail padding explicit): the ship's last point outside the
/// slab and a noted crossing waiting for its hand-over.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Entry {
    /// The gate's runtime ID.
    pub gate_id: u64,
    /// The ship's runtime ID.
    pub ship_id: u64,
    /// The tick of the pair's last update.
    pub tick: u64,
    /// The tick the crossing was noted.
    pub noted: u64,
    /// The gate as noted.
    pub gate: Address,
    /// The ship as noted.
    pub ship: Address,
    /// The ship's last point outside the slab (the gate's frame).
    pub x: f32,
    /// Its y.
    pub y: f32,
    /// Its z (across the disc).
    pub z: f32,
    /// +1 / -1: the side of that point; 0: none yet (or a gap in the updates).
    pub side: i8,
    /// 1: the record is in use.
    pub used: u8,
    /// 1: a crossing waits for its hand-over.
    pub pending: u8,
    /// 1: X4's own trigger took it.
    pub taken: u8,
    /// 1: X4's trigger touched the ship since the last point.
    pub touched: u8,
    /// C's tail padding.
    pub pad: [u8; 7],
}
impl Entry {
    /// A record not in use (C's memset 0).
    pub const EMPTY: Entry = Entry {
        gate_id: 0,
        ship_id: 0,
        tick: 0,
        noted: 0,
        gate: Address::new(0),
        ship: Address::new(0),
        x: 0.0,
        y: 0.0,
        z: 0.0,
        side: 0,
        used: 0,
        pending: 0,
        taken: 0,
        touched: 0,
        pad: [0; 7],
    };
}
x4::plain_struct!(Entry {
    gate_id,
    ship_id,
    tick,
    noted,
    gate,
    ship,
    x,
    y,
    z,
    side,
    used,
    pending,
    taken,
    touched,
    pad
});

/// X4's gate update (Gate slot 674).
pub type UpdateFn = extern "C" fn(Opaque);
/// X4's gate trigger (Gate slot 1068): the gate and the object that touched it.
pub type TriggerFn = extern "C" fn(Opaque, Opaque);
/// GetTransformRelativeTo: the component, its 4x4 matrix in and out, the time, the space, a flag.
pub type TransformFn = extern "C" fn(Opaque, *mut f32, f64, Opaque, u8);
/// The thread's game time (NULL before X4 set the thread up).
pub type NowFn = extern "C" fn() -> *mut f64;
/// The gate's tick.
pub type TickFn = extern "C" fn() -> u64;
/// IsClass of a component.
pub type IsClassFn = extern "C" fn(Opaque, c_int) -> c_int;
/// The gate's trigger disc: radius and half thickness through the pointers; 0 when unknown.
pub type DiscFn = extern "C" fn(Opaque, *mut f32, *mut f32) -> c_int;

/// X4's functions (set by the kept C pins) or a test's (C: gsw_fns, the table gsw_fn).
#[repr(C)]
pub struct Fns {
    /// X4's gate update.
    pub update: Cell<Option<UpdateFn>>,
    /// X4's gate trigger.
    pub trigger: Cell<Option<TriggerFn>>,
    /// GetTransformRelativeTo.
    pub gtr: Cell<Option<TransformFn>>,
    /// The thread's game time.
    pub now: Cell<Option<NowFn>>,
    /// The gate tick.
    pub tick: Cell<Option<TickFn>>,
    /// IsClass.
    pub is_class: Cell<Option<IsClassFn>>,
    /// The trigger disc.
    pub disc: Cell<Option<DiscFn>>,
}
x4::cell_struct!(Fns { update, trigger, gtr, now, tick, is_class, disc });
