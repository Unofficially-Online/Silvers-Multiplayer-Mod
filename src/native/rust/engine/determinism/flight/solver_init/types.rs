//! Solver init's page layout, modes, families and measurement records.
use x4::Address;

/// Pinned sites in the generated table (C's SINIT_SITES).
pub const SITES: usize = super::super::solver_init_sites::SITES.len();
/// Site families (C's SINIT_CATS).
pub const CATS: usize = 8;
/// Sites whose windows the tick check hashes per tick (C's SINIT_CHECK_PER_TICK).
pub const CHECK_PER_TICK: u32 = 16;
/// The stop reason of a failed check (C's SINIT_STOP_REASON).
pub const STOP_REASON: u32 = 254;
/// The byte of 'measure', and of 'cross' on slots 2..N (C's SINIT_MEASURE_FILL).
pub const MEASURE_FILL: u8 = 0xa5;
/// Blocks 'measure' queues and rows it keeps (C's SINIT_MEASURE_ROWS).
pub const MEASURE_ROWS: usize = 2048;
/// Blocks 'measure' queues per site (C's SINIT_MEASURE_PER_SITE).
pub const MEASURE_PER_SITE: i32 = 4;
/// The page's offsets: the allocation stub, its unwind data, the thunks (the constructor stub at 0).
pub const ALLOC_STUB: usize = 0x100;
/// The allocation stub's UNWIND_INFO (C's SINIT_UNWIND).
pub const UNWIND: usize = 0x180;
/// The first thunk (C's SINIT_THUNKS).
pub const THUNKS: usize = 0x200;
/// One site's thunk (C's SINIT_THUNK_BYTES).
pub const THUNK_BYTES: usize = 16;
/// The bytes the page's code takes: the stubs, the unwind data, a thunk per site (sinit_write_page's answer).
pub const CODE_BYTES: usize = THUNKS + SITES * THUNK_BYTES;
/// The page (C's SINIT_PAGE_BYTES).
pub const PAGE_BYTES: usize = (CODE_BYTES + 0xfff) & !0xfff;
/// The allocation stub's prolog: `sub rsp, 0x38` (C's SINIT_ALLOC_PROLOG).
pub const ALLOC_PROLOG: u8 = 4;
/// gate.solver_init with no arguments: every family but the motion solvers (6) skipped.
pub const SOLVERS_ONLY_SKIP: u32 = 0xff & !(1 << 6);
/// Where the page search starts (C's X4P(0xa00000u)).
pub const NEAR_ANCHOR: u32 = 0xa0_0000;
/// A site's call must reach the page with this much to spare each way.
pub const REACH_MARGIN: i64 = 0x1_0000;
/// The largest site window C copies (its stack copy).
pub const WINDOW_MAX: usize = 256;

/// No fill (C's SINIT_OFF).
pub const OFF: i32 = 0;
/// Zeros: the release mode (C's SINIT_ZERO).
pub const ZERO: i32 = 1;
/// Diagnostic: every block filled with the pattern and read back a tick later (C's SINIT_MEASURE).
pub const MEASURE: i32 = 2;
/// Diagnostic: slot 1 zeros, slots 2..N the pattern (C's SINIT_CROSS).
pub const CROSS: i32 = 3;
/// Diagnostic: the calls go through the stubs, nothing filled (C's SINIT_VERIFY).
pub const VERIFY: i32 = 4;

/// The families by number (C's sinit_cat_names).
pub const CAT_NAMES: [&str; CATS] =
    ["pathing", "movement", "ai", "physics", "jpm", "components", "solvers", "inline"];

/// A family's name; an unknown family reads as the first (C's `cat < SINIT_CATS ? cat : 0`).
pub fn cat_name(cat: u8) -> &'static str {
    CAT_NAMES[if usize::from(cat) < CATS { usize::from(cat) } else { 0 }]
}

/// A block 'measure' reads back one tick later (C's sinit_pending_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pending {
    /// The block (NULL: not yet written).
    pub block: Address,
    /// The gate tick of its allocation.
    pub tick: u64,
    /// Its site.
    pub site: u32,
    /// Its size.
    pub size: u32,
}

impl Pending {
    /// An empty entry.
    pub const NONE: Self = Self { block: Address::NULL, tick: 0, site: 0, size: 0 };
}

/// A block's bytes still holding the pattern, as 'measure' found them (C's sinit_row_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct MeasureRow {
    /// The gate tick of the allocation.
    pub tick: u64,
    /// The site.
    pub site: u32,
    /// The block's size.
    pub size: u32,
    /// Bytes still holding the pattern (0xffffffff: unreadable).
    pub unset: u32,
    /// Runs of such bytes (the first 8 kept).
    pub ranges: u32,
    /// Each kept run's offset.
    pub range_at: [u32; 8],
    /// Each kept run's length.
    pub range_len: [u32; 8],
}

impl MeasureRow {
    /// A zeroed row (C's memset).
    pub const ZERO: Self =
        Self { tick: 0, site: 0, size: 0, unset: 0, ranges: 0, range_at: [0; 8], range_len: [0; 8] };
}
