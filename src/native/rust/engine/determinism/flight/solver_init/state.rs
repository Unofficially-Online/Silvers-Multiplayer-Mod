//! What solver init keeps. Armed and restored on the UI thread; the allocating threads count through the
//! stubs (Interlocked words); the tick check runs on the main thread.
use core::ffi::c_void;

use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{CATS, CODE_BYTES, MEASURE_FILL, MEASURE_ROWS, MeasureRow, OFF, Pending, SITES};

/// A test's stand-in for a site's constructor (C's sinit_test_ctor).
pub type TestCtorFn = extern "C" fn(u32) -> *mut c_void;

/// The arming: the page, the mode and the diagnostic switches (UI thread at arm and restore).
pub struct Arming {
    /// Our page near the image: the stubs and a thunk per site (C's sinit_page).
    pub page: Cell<Address>,
    /// The calls go through our page.
    pub armed: Flag,
    /// The stop put X4's calls back.
    pub restored: Flag,
    /// The mode (OFF, ZERO, MEASURE, CROSS, VERIFY).
    pub mode: Cell<i32>,
    /// The allocation stub's unwind entry is registered.
    pub unwind_added: Flag,
    /// Per site: bit 0 its allocation call is ours, bit 1 its constructor call (in place).
    pub installed: Cell<[u8; SITES]>,
    /// The byte this slot fills with.
    pub fill_byte: Cell<u8>,
    /// native_gate_solver_init_fill (diagnostic): the byte of 'measure', and of 'cross' on slots 2..N.
    pub pattern: Cell<u8>,
    /// native_gate_solver_init_cats (diagnostic): the families 'measure' and 'cross' apply to, a bit each.
    pub cat_mask: Cell<u32>,
    /// native_gate_solver_init_skip (diagnostic): the families left unpatched.
    pub skip_mask: Cell<u32>,
    /// native_gate_solver_init_only (diagnostic): the first site index 'measure' and 'cross' apply to.
    pub only_lo: Cell<u32>,
    /// One past the last such index.
    pub only_hi: Cell<u32>,
    /// Where arming stopped, or the state.
    pub stage: Cell<CText>,
    /// The allocation stub's RUNTIME_FUNCTION: begin, end, unwind data (offsets into the page).
    pub unwind_entry: Cell<[u32; 3]>,
    /// Tests only: the image the call sites are read from (NULL: the image).
    pub test_image: Cell<Address>,
    /// Tests only: where a site's constructor is (None: the image).
    pub test_ctor: Cell<Option<TestCtorFn>>,
}

/// The allocating threads' counters (Interlocked).
pub struct Counts {
    /// Blocks filled per family.
    pub fills: [AtomicI64; CATS],
    /// Bytes filled.
    pub bytes: AtomicI64,
    /// Blocks filled.
    pub count: AtomicI64,
    /// Constructor stub calls from no in-place site.
    pub unknown: AtomicI64,
    /// Failed tick checks.
    pub failures: AtomicI64,
    /// Allocations of a site's pinned size.
    pub allocs: AtomicI64,
    /// Allocations of another size.
    pub other: AtomicI64,
    /// In-place solvers filled.
    pub inplace: AtomicI64,
    /// Per site: allocations of the pinned size.
    pub site_allocs: [AtomicI32; SITES],
    /// Per site: allocations of another size.
    pub site_other: [AtomicI32; SITES],
    /// Per site: the gate tick + 1 of its first other size.
    pub site_first_other: [AtomicI64; SITES],
}

/// The tick check's (main thread).
pub struct Tick {
    /// The next window the check hashes.
    pub check_at: Cell<u32>,
    /// The fill count at the last tick.
    pub last_count: Cell<i64>,
    /// The filled bytes at the last tick.
    pub last_bytes: Cell<i64>,
    /// The most blocks filled between two ticks.
    pub peak_fills: Cell<i64>,
    /// The most bytes filled between two ticks.
    pub peak_bytes: Cell<i64>,
    /// Blocks filled before the first tick (the load).
    pub first_fills: Cell<i64>,
    /// The first tick was counted.
    pub ticked: Flag,
    /// The page as it must be, for the ownership check (C's static `want`).
    pub want: Cell<[u8; CODE_BYTES]>,
}

/// 'measure': the first blocks per site, read back one tick later.
pub struct Measure {
    /// The queued blocks.
    pub pending: Cell<[Pending; MEASURE_ROWS]>,
    /// Blocks queued (Interlocked; may pass the queue's size).
    pub pending_n: AtomicI32,
    /// Per site: blocks seen (Interlocked).
    pub site_seen: [AtomicI32; SITES],
    /// The rows read back.
    pub rows: Cell<[MeasureRow; MEASURE_ROWS]>,
    /// Rows written.
    pub rows_n: Cell<u32>,
    /// Queued blocks read back.
    pub measured: Cell<u32>,
}

/// Solver init's state (C's sinit_* variables).
#[repr(C, align(16))]
pub struct State {
    /// The arming.
    pub arming: Arming,
    /// The counters.
    pub counts: Counts,
    /// The tick check's.
    pub tick: Tick,
    /// 'measure'.
    pub measure: Measure,
}

/// The one state.
pub static STATE: State = State {
    arming: Arming {
        page: Cell::new(Address::NULL),
        armed: Flag::new(false),
        restored: Flag::new(false),
        mode: Cell::new(OFF),
        unwind_added: Flag::new(false),
        installed: Cell::new([0; SITES]),
        fill_byte: Cell::new(0),
        pattern: Cell::new(MEASURE_FILL),
        cat_mask: Cell::new(0xff),
        skip_mask: Cell::new(0),
        only_lo: Cell::new(0),
        only_hi: Cell::new(SITES as u32),
        stage: Cell::new(CText::of(c"idle")),
        unwind_entry: Cell::new([0; 3]),
        test_image: Cell::new(Address::NULL),
        test_ctor: Cell::new(None),
    },
    counts: Counts {
        fills: [const { AtomicI64::new(0) }; CATS],
        bytes: AtomicI64::new(0),
        count: AtomicI64::new(0),
        unknown: AtomicI64::new(0),
        failures: AtomicI64::new(0),
        allocs: AtomicI64::new(0),
        other: AtomicI64::new(0),
        inplace: AtomicI64::new(0),
        site_allocs: [const { AtomicI32::new(0) }; SITES],
        site_other: [const { AtomicI32::new(0) }; SITES],
        site_first_other: [const { AtomicI64::new(0) }; SITES],
    },
    tick: Tick {
        check_at: Cell::new(0),
        last_count: Cell::new(0),
        last_bytes: Cell::new(0),
        peak_fills: Cell::new(0),
        peak_bytes: Cell::new(0),
        first_fills: Cell::new(0),
        ticked: Flag::new(false),
        want: Cell::new([0; CODE_BYTES]),
    },
    measure: Measure {
        pending: Cell::new([Pending::NONE; MEASURE_ROWS]),
        pending_n: AtomicI32::new(0),
        site_seen: [const { AtomicI32::new(0) }; SITES],
        rows: Cell::new([MeasureRow::ZERO; MEASURE_ROWS]),
        rows_n: Cell::new(0),
        measured: Cell::new(0),
    },
};
