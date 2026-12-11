//! Death's constants, X4's listener and wreck pose, the fixture's death record and the two row records (C:
//! determinism/random/death/types.h and death/death_all.h).
use x4::Cell;
use x4::c::Opaque;

/// The per-slot arrays' length (C's ACTOR_CAPACITY, registry's; compared with C at start).
pub const ACTOR_CAPACITY: usize = 30;
/// The fixture's death records (C's DEATH_EVENTS).
pub const EVENTS: usize = 64;
/// The keyed-death row ring (C's DEATH_ALL_ROWS).
pub const ALL_ROWS: u64 = 256;
/// The wreck clock row ring (C's WRECK_CLOCK_ROWS).
pub const WRECK_ROWS: u64 = 4096;
/// The seed domain of a fixture actor's kill ("DEATH_01").
pub const FIXTURE_DOMAIN: u64 = 0x4445_4154_485f_3031;
/// The seed domain of every keyed kill ('all': "DEATH_AL").
pub const ALL_DOMAIN: u64 = 0x4445_4154_485f_414c;
/// The admitted boot phase (C's `boot_phase == 3`).
pub const PHASE_ADMITTED: i32 = 3;
/// The low 24 bits of a wreck's address, as its row shows it.
pub const SELF_MASK: u64 = 0xff_ffff;
/// X4's kill listener of a ship (C's death_fn): ship, source, time, reason, killer.
pub type DeathFn = extern "C" fn(Opaque, Opaque, f64, u32, Opaque);
/// X4's pose function of a wreck controller (C's wreck_pose_fn): controller, out, time, flag.
pub type PoseFn = extern "C" fn(Opaque, Opaque, f64, u64) -> u64;

/// One fixture actor's kill (C's death_event): written by the UI thread, read by gate.death(i).
#[repr(C)]
pub struct EventCells {
    /// The tick of the kill.
    pub tick: Cell<u64>,
    /// The actor's kills so far, this one included.
    pub call: Cell<u64>,
    /// The listener's time argument, its bits.
    pub time: Cell<u64>,
    /// The thread's word as X4's listener began (0 without a word).
    pub before: Cell<u64>,
    /// The thread's word as X4's listener returned (0 without a word).
    pub after: Cell<u64>,
    /// The actor slot, 1-based.
    pub actor: Cell<u32>,
    /// The kill reason.
    pub reason: Cell<u32>,
}
x4::cell_struct!(EventCells { tick, call, time, before, after, actor, reason });

impl EventCells {
    /// An empty record (C's zeroed static).
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            call: Cell::new(0),
            time: Cell::new(0),
            before: Cell::new(0),
            after: Cell::new(0),
            actor: Cell::new(0),
            reason: Cell::new(0),
        }
    }

    /// Every field 0 (C's memset of the record).
    pub fn clear(&self) {
        for field in [&self.tick, &self.call, &self.time, &self.before, &self.after] {
            field.set(0);
        }
        self.actor.set(0);
        self.reason.set(0);
    }
}

/// One keyed death (C's death_all_row_t): written by the UI thread only.
pub struct AllRowCells {
    /// The tick.
    pub tick: Cell<u64>,
    /// The ship's portable key.
    pub key: Cell<u64>,
    /// The listener's time argument, its bits.
    pub time: Cell<u64>,
    /// The thread's game time as the listener entered, its bits.
    pub clock: Cell<u64>,
    /// The kill reason.
    pub reason: Cell<u32>,
}

impl AllRowCells {
    /// An empty row (C's zeroed static).
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            key: Cell::new(0),
            time: Cell::new(0),
            clock: Cell::new(0),
            reason: Cell::new(0),
        }
    }
}

/// One wreck pose read (C's wreck_clock_row_t): any thread writes rows.
pub struct WreckRowCells {
    /// The tick.
    pub tick: Cell<u64>,
    /// The wreck controller's address.
    pub this: Cell<u64>,
    /// The time asked for, its bits.
    pub time: Cell<u64>,
    /// The calling thread's game time, its bits.
    pub cur: Cell<u64>,
    /// The calling thread's previous game time, its bits.
    pub prev: Cell<u64>,
    /// The first four X4 return addresses (9.00 RVAs).
    pub chain: [Cell<u32>; 4],
    /// 0 the UI thread, 1 the main thread, 2 another.
    pub thread: Cell<u8>,
}

impl WreckRowCells {
    /// An empty row (C's zeroed static).
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            this: Cell::new(0),
            time: Cell::new(0),
            cur: Cell::new(0),
            prev: Cell::new(0),
            chain: [const { Cell::new(0) }; 4],
            thread: Cell::new(0),
        }
    }
}
