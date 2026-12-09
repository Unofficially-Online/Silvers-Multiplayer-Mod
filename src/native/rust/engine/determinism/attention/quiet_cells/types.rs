//! The module's modes, limits and records (C's quiet_cells/types.h), and `Lanes`: the four f32 lanes of an SSE
//! register with C's packed operations, lane by lane.
use x4::{Address, Cell};

/// What the module does with an entry (C's QC_OFF / QC_CHECK / QC_SKIP; qc_mode keeps any int).
pub mod mode {
    /// X4 is asked about every entry, nothing is counted (C's QC_OFF).
    pub const OFF: i32 = 0;
    /// X4 is asked about every entry and a quiet one is compared before and after (C's QC_CHECK).
    pub const CHECK: i32 = 1;
    /// A quiet entry is not given to X4 (C's QC_SKIP).
    pub const SKIP: i32 = 2;
}

/// Regions of one cluster's list the pass keeps (C's QC_REGIONS).
pub const REGIONS: usize = 512;
/// Fields of all those regions (C's QC_FIELDS).
pub const FIELDS: usize = 8192;
/// Keys of an entry's map compared in check mode (C's QC_KEYS).
pub const KEYS: usize = 64;
/// Levels of a pass's store kept at once (C's QC_LEVELS).
pub const LEVELS: usize = 8;
/// The deepest node of an entry's map the check walk visits (C's `depth > 64u`).
pub const WALK_DEPTH: u32 = 64;
/// Cells of a level window per axis the search tries (C's `n < 64u`).
pub const WINDOW_MAX: u32 = 64;

/// `a < b` is false, a NaN on either side included (C's cmpnltps per lane).
pub fn not_less(a: f32, b: f32) -> bool {
    a.partial_cmp(&b) != Some(core::cmp::Ordering::Less)
}

/// `a >= b` is false, a NaN on either side included (C's comiss with jae not taken).
pub fn not_at_least(a: f32, b: f32) -> bool {
    matches!(a.partial_cmp(&b), None | Some(core::cmp::Ordering::Less))
}

/// Four f32 lanes as an SSE register holds them (C's __m128). Each operation is the packed instruction's,
/// lane by lane: an IEEE single operation per lane, so the results are bit for bit C's.
#[derive(Clone, Copy, Debug, Default)]
#[repr(C, align(16))]
pub struct Lanes(pub [f32; 4]);

impl Lanes {
    /// All lanes zero (C's _mm_setzero_ps).
    pub const ZERO: Lanes = Lanes([0.0; 4]);

    /// One value in every lane (C's _mm_set1_ps).
    pub const fn splat(value: f32) -> Lanes {
        Lanes([value; 4])
    }

    /// Lane `i`.
    pub const fn lane(self, i: usize) -> f32 {
        self.0[i]
    }

    /// Lane by lane `self + other` (C's _mm_add_ps(self, other)).
    pub fn add(self, other: Lanes) -> Lanes {
        Lanes(core::array::from_fn(|i| self.0[i] + other.0[i]))
    }

    /// Lane by lane `self - other` (C's _mm_sub_ps(self, other)).
    pub fn sub(self, other: Lanes) -> Lanes {
        Lanes(core::array::from_fn(|i| self.0[i] - other.0[i]))
    }

    /// Lane by lane `self * other` (C's _mm_mul_ps(self, other)).
    pub fn mul(self, other: Lanes) -> Lanes {
        Lanes(core::array::from_fn(|i| self.0[i] * other.0[i]))
    }

    /// Every lane with its sign bit cleared (C's _mm_andnot_ps(-0.0f, self)).
    pub fn abs(self) -> Lanes {
        Lanes(self.0.map(f32::abs))
    }

    /// Lane `i` in x, y and z, w kept (C's _mm_shuffle_ps(self, self, 0xc0 / 0xd5 / 0xea) for i = 0 / 1 / 2).
    pub fn spread(self, i: usize) -> Lanes {
        Lanes([self.0[i], self.0[i], self.0[i], self.0[3]])
    }

    /// The x, y, z lanes all pass `test` against `other`'s (C's `(_mm_movemask_ps(_mm_cmp.._ps(..)) & 7) == 7`).
    pub fn all_xyz(self, other: Lanes, test: impl Fn(f32, f32) -> bool) -> bool {
        (0..3).all(|i| test(self.0[i], other.0[i]))
    }

    /// One of the x, y, z lanes passes `test` against `other`'s (C's `_mm_movemask_ps(_mm_cmp.._ps(..)) & 7`).
    pub fn any_xyz(self, other: Lanes, test: impl Fn(f32, f32) -> bool) -> bool {
        (0..3).any(|i| test(self.0[i], other.0[i]))
    }
}

/// A region of the pass's list, as the box test uses it (C's qc_region_t; the module's own).
pub struct Region {
    /// The region object.
    pub region: Cell<Address>,
    /// Its position (the transform's first row).
    pub pos: Cell<Lanes>,
    /// The transform's first column (x of each row; w = the last row's w).
    pub col0: Cell<Lanes>,
    /// The transform's second column.
    pub col1: Cell<Lanes>,
    /// The transform's third column.
    pub col2: Cell<Lanes>,
    /// Its bounds' low corner (centre - extent).
    pub lo: Cell<Lanes>,
    /// Its bounds' high corner (extent + centre).
    pub hi: Cell<Lanes>,
    /// Its first field in the field table.
    pub first: Cell<u32>,
    /// Its number of fields there.
    pub count: Cell<u32>,
    /// Its fields are in the table (read at the first cell inside it).
    pub listed: Cell<bool>,
}

impl Region {
    /// A zeroed region (C's static storage).
    pub const fn empty() -> Region {
        Region {
            region: Cell::new(Address::NULL),
            pos: Cell::new(Lanes::ZERO),
            col0: Cell::new(Lanes::ZERO),
            col1: Cell::new(Lanes::ZERO),
            col2: Cell::new(Lanes::ZERO),
            lo: Cell::new(Lanes::ZERO),
            hi: Cell::new(Lanes::ZERO),
            first: Cell::new(0),
            count: Cell::new(0),
            listed: Cell::new(false),
        }
    }
}

/// A field of a region, with what X4's walk reads of it (C's qc_field_t; the module's own).
pub struct FieldRow {
    /// The field object.
    pub field: Cell<Address>,
    /// The level of its radii row ([row+0x10] as an int).
    pub level: Cell<i32>,
    /// The radius of its radii row ([row+4]).
    pub radius: Cell<f32>,
    /// It makes objects (its vtable's answer) and has a row.
    pub makes: Cell<bool>,
}

impl FieldRow {
    /// A zeroed field (C's static storage).
    pub const fn empty() -> FieldRow {
        FieldRow {
            field: Cell::new(Address::NULL),
            level: Cell::new(0),
            radius: Cell::new(0.0),
            makes: Cell::new(false),
        }
    }
}

/// What the pass has read (C's qc_cache_t; the tests read `levels`).
#[repr(C)]
pub struct Cache {
    /// The epoch the regions were read in.
    pub epoch: Cell<i64>,
    /// The region camera's gave-way count they were read at.
    pub gave_way: Cell<i64>,
    /// The region list's begin they were read from.
    pub begin: Cell<Address>,
    /// Its end.
    pub end: Cell<Address>,
    /// 1 when the regions could be read (C's int).
    pub usable: Cell<i32>,
    /// Regions read.
    pub regions: Cell<u32>,
    /// Fields read.
    pub fields: Cell<u32>,
    /// Levels chosen.
    pub levels: Cell<u32>,
}
x4::cell_struct!(Cache { epoch, gave_way, begin, end, usable, regions, fields, levels });

impl Cache {
    /// A zeroed cache (C's static storage).
    pub const fn empty() -> Cache {
        Cache {
            epoch: Cell::new(0),
            gave_way: Cell::new(0),
            begin: Cell::new(Address::NULL),
            end: Cell::new(Address::NULL),
            usable: Cell::new(0),
            regions: Cell::new(0),
            fields: Cell::new(0),
            levels: Cell::new(0),
        }
    }

    /// Zero every field in C's order (C's memset of qc_cache).
    pub fn clear(&self) {
        self.epoch.set(0);
        self.gave_way.set(0);
        self.begin.set(Address::NULL);
        self.end.set(Address::NULL);
        self.usable.set(0);
        self.regions.set(0);
        self.fields.set(0);
        self.levels.set(0);
    }
}

/// A level of the pass's store: the regions with a field of that level, and those of them in reach of its
/// window of cells (C's qc_level_t; the tests read `all` and `close`).
#[repr(C, align(16))]
pub struct Level {
    /// The level's key.
    pub s: Cell<i32>,
    /// Regions in `any`.
    pub all: Cell<u32>,
    /// Regions in `near_by`.
    pub close: Cell<u32>,
    /// The camera the choice was made for.
    pub camera: Cell<Lanes>,
    /// The window's reach in every lane (-1: no window).
    pub reach: Cell<Lanes>,
    /// Every region with a field of the level.
    pub any: Cell<[u16; REGIONS]>,
    /// Those of them in reach of the window.
    pub near_by: Cell<[u16; REGIONS]>,
}
x4::cell_struct!(Level { s, all, close, camera, reach, any, near_by });

impl Level {
    /// A zeroed level (C's static storage).
    pub const fn empty() -> Level {
        Level {
            s: Cell::new(0),
            all: Cell::new(0),
            close: Cell::new(0),
            camera: Cell::new(Lanes::ZERO),
            reach: Cell::new(Lanes::ZERO),
            any: Cell::new([0; REGIONS]),
            near_by: Cell::new([0; REGIONS]),
        }
    }
}

/// What a quiet entry must still be after X4's call (C's qc_state_t; the tests take it from qc_state).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct EntrySnapshot {
    /// The entry's zone word.
    pub zone: usize,
    /// Its map's size.
    pub count: u64,
    /// Its second map's size.
    pub count2: u64,
    /// Keys walked (may pass KEYS; only KEYS are kept).
    pub keys: u32,
    /// Padding C's layout has before `key` (zero).
    pub pad: u32,
    /// The first KEYS keys in order.
    pub key: [usize; KEYS],
}
x4::plain_struct!(EntrySnapshot { zone, count, count2, keys, pad, key });

impl EntrySnapshot {
    /// All zero (C's memset).
    pub const fn empty() -> EntrySnapshot {
        EntrySnapshot { zone: 0, count: 0, count2: 0, keys: 0, pad: 0, key: [0; KEYS] }
    }
}
