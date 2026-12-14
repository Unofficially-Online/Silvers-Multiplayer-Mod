//! What the module keeps: the cpu sets and the caches read at arming (UI thread), the role and the cores now
//! (the gate tick, main thread), the moves (interlocked) and the stage.
use core::ffi::c_int;
use x4::{Address, AtomicI32, CText, Cell, Global};

use super::types::{Cache, Core, PROCESSORS, SETS_BYTES, SetFn};

/// The module's state (C's file-scope variables, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// The shared list's view (null until armed).
    pub list: Cell<Address>,
    /// SetProcessDefaultCpuSets.
    pub set: Cell<Option<SetFn>>,
    /// SetThreadSelectedCpuSets.
    pub set_thread: Cell<Option<SetFn>>,
    /// The CPU set of each logical processor (0: none).
    pub id: Cell<[u32; PROCESSORS]>,
    /// Every logical processor.
    pub all: Cell<u64>,
    /// The large cache (mask 0: none).
    pub home: Cell<Cache>,
    /// The next largest cache's bytes.
    pub next_bytes: Cell<u32>,
    /// The cores read.
    pub cores: Cell<[Core; PROCESSORS]>,
    /// How many.
    pub core_count: Cell<u32>,
    /// Cores of the large cache.
    pub home_cores: Cell<u32>,
    /// Cores of the fastest efficiency class.
    pub fast_cores: Cell<u32>,
    /// Live X4 of the list at the last look.
    pub x4s: Cell<u32>,
    /// Looks in a row as the slower one.
    pub looks: Cell<u32>,
    /// This X4's step, smoothed (microseconds).
    pub busy: Cell<i32>,
    /// native_gate_cpu_core: 0 off, 1 on, 2 turns.
    pub own: Cell<c_int>,
    /// 1 while armed.
    pub armed: Cell<c_int>,
    /// -2 none yet, -1 every processor, 0 the large cache, 1 the others.
    pub role_now: Cell<c_int>,
    /// The simulation thread's core (0: none).
    pub core_now: Cell<u64>,
    /// The processors the process has.
    pub base_now: Cell<u64>,
    /// Whose core it is.
    pub thread: Cell<u32>,
    /// The ideal processor it had.
    pub ideal: Cell<u32>,
    /// The last look (GetTickCount64).
    pub polled: Cell<u64>,
    /// The 256-step turn of the last look.
    pub turn: Cell<u64>,
    /// Role or processor changes.
    pub moves: AtomicI32,
    /// Core changes.
    pub core_moves: AtomicI32,
    /// "off", "api", "groups", "affinity", "caches", "cpu_sets", "one_cache", "equal_caches", "few_cores",
    /// "list", "armed", "set", "restored".
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    list: Cell::new(Address::NULL),
    set: Cell::new(None),
    set_thread: Cell::new(None),
    id: Cell::new([0; PROCESSORS]),
    all: Cell::new(0),
    home: Cell::new(Cache { mask: 0, bytes: 0 }),
    next_bytes: Cell::new(0),
    cores: Cell::new([Core { mask: 0, speed: 0 }; PROCESSORS]),
    core_count: Cell::new(0),
    home_cores: Cell::new(0),
    fast_cores: Cell::new(0),
    x4s: Cell::new(0),
    looks: Cell::new(0),
    busy: Cell::new(0),
    own: Cell::new(0),
    armed: Cell::new(0),
    role_now: Cell::new(-2),
    core_now: Cell::new(0),
    base_now: Cell::new(0),
    thread: Cell::new(0),
    ideal: Cell::new(0),
    polled: Cell::new(0),
    turn: Cell::new(0),
    moves: AtomicI32::new(0),
    core_moves: AtomicI32::new(0),
    stage: Cell::new(CText::of(c"off")),
};

/// The system CPU set information read at arming (C's function-level static buffer).
pub static SETS: Global<[u8; SETS_BYTES]> = Global::new([0; SETS_BYTES]);
