//! The module's state and its record types. The Gravidar thread writes the rows and the post counters (one at a
//! time, guarded by `busy`); the UI thread arms, reads the status and the rows.
use x4::c::Opaque;
use x4::data::{gravidar_scan_entry, gravidar_zone_group};
use x4::{AtomicI32, AtomicI64, Cell, Flag};

/// Rows kept.
pub const RING: usize = 4096;
/// Contacts listed per row and kind.
pub const LIST: usize = 8;
/// Contacts of one set, at most.
pub const SET_MAX: usize = 4096;
/// Rows kept per tick.
pub const TICK_ROWS: u64 = 2048;
/// Scan entries walked per row, at most.
pub const ENTRIES_MAX: usize = 65536;
/// Scan entries read at once.
pub const CHUNK: usize = 64;
/// A contact counts as an edge case from this share of the pair bound.
pub const EDGE: f32 = 0.97;
/// A scan entry's size in bytes.
pub const ENTRY_BYTES: usize = gravidar_scan_entry::STRIDE as usize;
/// A zone group's size in bytes.
pub const GROUP_BYTES: usize = gravidar_zone_group::proposed::SIZE as usize;

/// X4's registry Find as C declares it (tests put their own in `find_override`).
pub type FindFn = extern "C" fn(Opaque, u64, u32) -> Opaque;

/// `Item::state`: the contact was found in a scan walk.
pub const FOUND: u8 = 1;
/// `Row::state`: the row is the probe's.
pub const PROBE: u8 = 2;

/// World key classes (determinism/creation/world_identity.h).
pub const KEY_SAVED: u32 = 0;
/// Key class of a created ID.
pub const KEY_CREATED: u32 = 1;
/// Key class of a contact without a portable key.
pub const KEY_NONE: u32 = 2;

/// One contact with its scan inputs (floats as bits).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Item {
    /// The portable key, or the runtime ID when the contact has none.
    pub key: u64,
    /// The contact's runtime ID.
    pub runtime: u64,
    /// Key class: saved, created or none.
    pub klass: u32,
    /// Vtable RVA of an unmapped contact.
    pub class_rva: u32,
    /// Position as f32 bits.
    pub pos: [u32; 3],
    /// Distance to the scanner as f32 bits.
    pub distance: u32,
    /// The pair bound as f32 bits.
    pub bound: u32,
    /// Visibility as f32 bits.
    pub visibility: u32,
    /// Size as f32 bits.
    pub size: u32,
    /// The zone group the contact was gathered in.
    pub group: u32,
    /// The scan entry's seven flag bytes as bits.
    pub flags: u8,
    /// FOUND when a scan walk gathered it.
    pub state: u8,
    /// 1 when gathered in the wide list.
    pub wide: u8,
}

/// One post row.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct PostRow {
    /// The tick of the post.
    pub tick: u64,
    /// The posting unit's portable key.
    pub unit: u64,
    /// The unit's last scan time as f64 bits.
    pub time: u64,
    /// Contacts now.
    pub now: u32,
    /// Contacts before.
    pub old: u32,
    /// Contacts added (all, listed or not).
    pub added: u32,
    /// Contacts removed (all, listed or not).
    pub removed: u32,
    /// Edge candidates listed.
    pub edges: u32,
    /// The scanner's position as f32 bits.
    pub pos: [u32; 3],
    /// The scanner's range as f32 bits.
    pub range: u32,
    /// The scanner's factor as f32 bits.
    pub factor: u32,
    /// The scanner's size as f32 bits.
    pub size: u32,
    /// The scanner's visibility as f32 bits.
    pub visibility: u32,
    /// The scanner's zone group.
    pub group: u32,
    /// Zone groups of the scanner's sector.
    pub groups: u32,
    /// Key class of the unit.
    pub unit_klass: u8,
    /// The scanner's scan entry flags as bits.
    pub flags: u8,
    /// FOUND when the scanner's group was found; PROBE for the probe's rows.
    pub state: u8,
    /// 1 when the scanner sits in the wide list.
    pub wide: u8,
    /// The first added contacts.
    pub plus: [Item; LIST],
    /// The first removed contacts.
    pub minus: [Item; LIST],
    /// Contacts near the pair bound.
    pub edge: [Item; LIST],
}

/// The scanning unit's inputs as floats (the pair bound).
#[derive(Clone, Copy)]
pub struct Scanner {
    /// Position.
    pub pos: [f32; 3],
    /// Scan range.
    pub range: f32,
    /// Range factor.
    pub factor: f32,
    /// Size.
    pub size: f32,
    /// Runtime ID of the scanner.
    pub runtime: u64,
}

/// An empty item.
pub const NO_ITEM: Item = Item {
    key: 0,
    runtime: 0,
    klass: 0,
    class_rva: 0,
    pos: [0; 3],
    distance: 0,
    bound: 0,
    visibility: 0,
    size: 0,
    group: 0,
    flags: 0,
    state: 0,
    wide: 0,
};

/// An empty row.
pub const NO_ROW: PostRow = PostRow {
    tick: 0,
    unit: 0,
    time: 0,
    now: 0,
    old: 0,
    added: 0,
    removed: 0,
    edges: 0,
    pos: [0; 3],
    range: 0,
    factor: 0,
    size: 0,
    visibility: 0,
    group: 0,
    groups: 0,
    unit_klass: 0,
    flags: 0,
    state: 0,
    wide: 0,
    plus: [NO_ITEM; LIST],
    minus: [NO_ITEM; LIST],
    edge: [NO_ITEM; LIST],
};

/// A scanner of zeros.
pub const NO_SCANNER: Scanner = Scanner { pos: [0.0; 3], range: 0.0, factor: 0.0, size: 0.0, runtime: 0 };

/// What the module keeps.
#[repr(C, align(16))]
pub struct State {
    /// The rows: the Gravidar thread writes, the UI thread reads.
    pub ring: Cell<[PostRow; RING]>,
    /// The unit's contacts now, sorted: C's static work buffer, used by one note at a time (the `busy` guard).
    pub new_set: Cell<[u64; SET_MAX]>,
    /// The scan entry's contacts before, sorted: a second work buffer.
    pub old_set: Cell<[u64; SET_MAX]>,
    /// The post row being built (C's `static gpost_row_t r` of the post note): one note at a time.
    pub post_row: Cell<[PostRow; 1]>,
    /// The probe row being built (C's `static gpost_row_t r` of the probe note).
    pub probe_row: Cell<[PostRow; 1]>,
    /// The post note's own scan entry (C's `static unsigned char self[]`).
    pub post_own: Cell<[u8; ENTRY_BYTES]>,
    /// The probe note's own scan entry (C's `static unsigned char self[]`).
    pub probe_own: Cell<[u8; ENTRY_BYTES]>,
    /// Row text buffers of a ring row: three lists and the zone (C's statics `plus`, `minus`, `edge`, `zone`).
    pub list_text: Cell<[[u8; 1536]; 3]>,
    /// The zone text of a ring row.
    pub zone_text: Cell<[u8; 48]>,
    /// The Lua row text (C's `static char out[4608]`).
    pub lua_out: Cell<[u8; 4608]>,
    /// Scan entries read by one walk step: a work buffer of CHUNK entries.
    pub chunk: Cell<[u8; CHUNK * ENTRY_BYTES]>,
    /// Posting is on (Interlocked); `restore` turns it off.
    pub active: AtomicI32,
    /// A note is being made (Interlocked): the sets and the chunk belong to it.
    pub busy: AtomicI32,
    /// Armed once.
    pub armed: Flag,
    /// Rows written (Interlocked).
    pub rows: AtomicI64,
    /// Posts seen, changes with an added or removed contact, posts that were only timers.
    pub posts: Cell<u64>,
    /// Posts that added or removed a contact.
    pub changes: Cell<u64>,
    /// Posts that changed nothing (timer posts).
    pub timers: Cell<u64>,
    /// Rows dropped past the per-tick limit.
    pub dropped: Cell<u64>,
    /// Contacts without a portable key.
    pub unmapped: Cell<u64>,
    /// Failed reads.
    pub failures: Cell<u64>,
    /// Sets or walks past their limit.
    pub oversize: Cell<u64>,
    /// Digest of the changes.
    pub digest: Cell<u64>,
    /// The tick of the last row and the rows of that tick.
    pub tick: Cell<u64>,
    /// Rows pushed in that tick.
    pub tick_rows: Cell<u64>,
    /// Posts whose unit has no group, contacts not found by the walk.
    pub homeless: Cell<u64>,
    /// Listed contacts the walk did not find.
    pub absent: Cell<u64>,
    /// The probe's unit and contact (saved IDs), and the contact's runtime ID once known.
    pub probe_unit: Cell<u64>,
    /// Tests only: their own registry Find (None: X4's).
    pub find_override: Cell<Option<FindFn>>,
    /// The probe's contact (saved ID).
    pub probe_contact: Cell<u64>,
    /// The probe contact's runtime ID once known (0: not yet).
    pub probe_runtime: Cell<u64>,
}

/// The module's state.
pub static STATE: State = State {
    ring: Cell::new([NO_ROW; RING]),
    new_set: Cell::new([0; SET_MAX]),
    old_set: Cell::new([0; SET_MAX]),
    post_row: Cell::new([NO_ROW]),
    probe_row: Cell::new([NO_ROW]),
    post_own: Cell::new([0; ENTRY_BYTES]),
    probe_own: Cell::new([0; ENTRY_BYTES]),
    list_text: Cell::new([[0; 1536]; 3]),
    zone_text: Cell::new([0; 48]),
    lua_out: Cell::new([0; 4608]),
    chunk: Cell::new([0; CHUNK * ENTRY_BYTES]),
    active: AtomicI32::new(0),
    busy: AtomicI32::new(0),
    armed: Flag::new(false),
    rows: AtomicI64::new(0),
    posts: Cell::new(0),
    changes: Cell::new(0),
    timers: Cell::new(0),
    dropped: Cell::new(0),
    unmapped: Cell::new(0),
    failures: Cell::new(0),
    oversize: Cell::new(0),
    digest: Cell::new(0),
    tick: Cell::new(0),
    tick_rows: Cell::new(0),
    homeless: Cell::new(0),
    absent: Cell::new(0),
    probe_unit: Cell::new(0),
    find_override: Cell::new(None),
    probe_contact: Cell::new(0),
    probe_runtime: Cell::new(0),
};

/// One more of a counter.
pub fn count(counter: &Cell<u64>) {
    counter.set(counter.get().wrapping_add(1));
}
