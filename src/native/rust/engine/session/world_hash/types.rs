//! The census's records as C lays them out (session/world_hash/types.h): rows, hash inputs, watches, caches.
use x4::c::Opaque;
use x4::crt::CBlock;
use x4::{AtomicI32, CText, Cell};

use super::super::world_nav::RAW_BYTES;

/// The four domains every row hashes: topology, health, motion, timing.
pub const DOMAINS: usize = 4;
/// Bytes of one domain's hash input buffer.
pub const DATA_BYTES: usize = 1024;
/// Bytes of a row's kept timing fields.
pub const TIMING_BYTES: usize = 96;
/// Watched saved keys at most.
pub const WATCH_MAX: usize = 64;
/// Created rows at most (determinism/creation's CREATED_LIVE).
pub const CREATED_MAX: u32 = 524_288;
/// Changed rows per Lua page.
pub const PAGE_ROWS: u32 = 12;
/// Record files kept at most.
pub const RECORD_KEEP_MAX: u32 = 16;
/// Bytes of one record row, newline included (C: WORLD_RECORD_ROW).
pub const RECORD_ROW: usize = 171;
/// Changed rows a record file keeps at most (C: WORLD_RECORD_ROWS_MAX).
pub const RECORD_ROWS_MAX: u32 = 131_072;
/// WORLD_STATIC ticks listed at most.
pub const STATIC_TICKS: usize = 8;
/// Bytes of the last capture's summary text.
pub const SUMMARY_BYTES: usize = 768;
/// Bytes of the last capture's state text.
pub const STATE_BYTES: usize = 384;
/// Characters of a record path (Windows MAX_PATH).
pub const PATH_UNITS: usize = 260;
/// The navigation code pins the schema-2 census checks.
pub const NAV_PINS: usize = 10;
/// Bytes of one domain's aggregate buffer: the saved key and the SHA-256 of 1024 rows.
pub const AGGREGATE_BYTES: usize = 40_960;
/// Class cache entries.
pub const CLASS_CACHE: usize = 512;
/// The camera anchor, its children and theirs read as the client's own.
pub const VIEW_DEPTH: u32 = 3;
/// The domains' names in the Lua detail row.
pub const DOMAIN_NAMES: [&str; DOMAINS] = ["topology", "health", "motion", "timing"];

/// Row flag: the object is present.
pub const FLAG_PRESENT: u32 = 1;
/// Row flag: health read (destructible).
pub const FLAG_HEALTH: u32 = 2;
/// Row flag: motion read (positional); the record's k file lists these.
pub const FLAG_MOTION: u32 = 4;
/// Row flag: the movement controller is not one the census decodes.
pub const FLAG_MOTION_UNKNOWN: u32 = 8;
/// Row flag: a reference without a portable key.
pub const FLAG_REFERENCE_UNKNOWN: u32 = 16;
/// Row flag: the class bitmap could not be read.
pub const FLAG_CLASS_UNKNOWN: u32 = 32;

/// Class flags of a vtable: destructible (class 36).
pub const CLASS_DESTRUCTIBLE: u32 = 1;
/// Class flags: positional (class 77).
pub const CLASS_POSITIONAL: u32 = 2;
/// Class flags: object (class 73), the controllables WORLD_STATIC lists.
pub const CLASS_OBJECT: u32 = 4;
/// Class flags: the bitmap could not be read.
pub const CLASS_UNKNOWN: u32 = 0x8000_0000;

/// One object's census row (C: world_hash_item).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Item {
    /// Runtime ID; 0 for a joiner's row of a gone object.
    pub runtime: u64,
    /// Saved (portable) key; bit 63 marks a created object.
    pub saved: u64,
    /// The parent's portable key.
    pub parent: u64,
    /// The object's vtable as a 9.00 RVA (0 absent).
    pub r#type: u32,
    /// Row flags (FLAG_*).
    pub flags: u32,
    /// The movement controller's vtable RVA (0 none): the full record's k file.
    pub ctl: u32,
    /// The four domain hashes.
    pub hash: [[u8; 32]; DOMAINS],
    /// The timing domain's fields after the common 16 bytes.
    pub timing: [u8; TIMING_BYTES],
    /// Bytes used in `timing`.
    pub timing_length: u8,
    /// The navigation encoding's raw bytes (schema 2).
    pub nav_raw: [u8; RAW_BYTES],
    /// Bytes used in `nav_raw` (0 or RAW_BYTES).
    pub nav_raw_length: u8,
    /// Alignment before the raw health fields.
    pub align_health: [u8; 7],
    /// Hull double bits from the health input.
    pub raw_hull: u64,
    /// Shield value bits from the shield text.
    pub raw_shield: u64,
    /// Last shield change time bits from the shield text.
    pub raw_shield_changed: u64,
    /// Bit 0 marks hull, bit 1 marks both shield fields.
    pub raw: u8,
    /// C's tail padding (the row is 8-aligned).
    pub pad: [u8; 7],
}
x4::plain_struct!(Item {
    runtime,
    saved,
    parent,
    r#type,
    flags,
    ctl,
    hash,
    timing,
    timing_length,
    nav_raw,
    nav_raw_length,
    align_health,
    raw_hull,
    raw_shield,
    raw_shield_changed,
    raw,
    pad
});

impl Item {
    /// A row of `runtime` and `saved`, every other byte zero (C's `(world_hash_item){.runtime = .., .saved = ..}`).
    pub const fn row(runtime: u64, saved: u64) -> Item {
        Item {
            runtime,
            saved,
            parent: 0,
            r#type: 0,
            flags: 0,
            ctl: 0,
            hash: [[0; 32]; DOMAINS],
            timing: [0; TIMING_BYTES],
            timing_length: 0,
            nav_raw: [0; RAW_BYTES],
            nav_raw_length: 0,
            align_health: [0; 7],
            raw_hull: 0,
            raw_shield: 0,
            raw_shield_changed: 0,
            raw: 0,
            pad: [0; 7],
        }
    }
}

/// One domain's hash input (C: world_hash_data).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Data {
    /// The bytes, in the order they are hashed.
    pub data: [u8; DATA_BYTES],
    /// Bytes used.
    pub length: u32,
}

impl Data {
    /// An empty buffer.
    pub const EMPTY: Data = Data { data: [0; DATA_BYTES], length: 0 };
}

/// A watched saved key and the hash inputs of its last capture (C: world_hash_watch).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Watch {
    /// The watched saved key.
    pub saved: u64,
    /// Its runtime ID at the last capture.
    pub runtime: u64,
    /// Its object at the last capture.
    pub object: Opaque,
    /// The four domains' inputs at the last capture.
    pub data: [Data; DOMAINS],
}

impl Watch {
    /// An empty watch (C's memset).
    pub const EMPTY: Watch =
        Watch { saved: 0, runtime: 0, object: Opaque::NULL, data: [Data::EMPTY; DOMAINS] };
}

/// One vtable's class flags (C: world_class_cache).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ClassCache {
    /// The vtable's address.
    pub vtable: usize,
    /// Its class flags (CLASS_*).
    pub flags: u32,
}

/// Which navigation bank X4 reads and which it writes (C: world_bank_phase).
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct BankPhase {
    /// The bank read.
    pub read: u32,
    /// The bank written.
    pub write: u32,
}

impl BankPhase {
    /// Both zero.
    pub const ZERO: BankPhase = BankPhase { read: 0, write: 0 };
}

/// One navigation code pin: where, how long and the SHA-256 of the bytes (C: world_nav_pin).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pin {
    /// The code's RVA.
    pub rva: u32,
    /// Bytes pinned.
    pub length: u32,
    /// The expected SHA-256 as text.
    pub sha: CText,
}

/// The record writer's job (C: world_record_job_t): the UI thread fills it, the writer thread reads it.
#[repr(C)]
pub struct Job {
    /// The record's text (C heap); freed when settled.
    pub buffer: Cell<Option<CBlock<u8>>>,
    /// Bytes of the header line.
    pub head: Cell<usize>,
    /// Bytes of the whole record.
    pub length: Cell<usize>,
    /// Rows after the header.
    pub rows: Cell<u32>,
    /// 1 for a full record.
    pub full: Cell<i32>,
    /// The record file's path (UTF-16, 0 ended).
    pub path: Cell<[u16; PATH_UNITS]>,
    /// The full record's k file path.
    pub kpath: Cell<[u16; PATH_UNITS]>,
    /// 1 when the writer made its file (Interlocked).
    pub ok: AtomicI32,
}
x4::cell_struct!(Job { buffer, head, length, rows, full, path, kpath, ok });
