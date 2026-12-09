//! The census's records as C lays them out (session/world_hash/types.h): rows, hash inputs, watches, caches.
use x4::c::Opaque;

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
