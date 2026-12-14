//! The join's records the Rust parts fill or keep: a context's key, a cue's key, the key caches.
use x4::crt::CBlock;

/// The cached pointer vectors (C's JOIN_VECS).
pub const VECS: usize = 64;

/// The slots of each key cache (C's JOIN_ROOTS).
pub const ROOTS: usize = 4096;

/// A context's key (C's join_ctx_rec): its owner's portable key, its script, the owner's class, the script's
/// saved version.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct CtxRecord {
    /// The owner entity's portable key (0: none).
    pub owner: u64,
    /// The script's key (0: unreadable).
    pub script: u64,
    /// The owner's key class (world_identity.h's WORLD_KEY_*).
    pub klass: u32,
    /// The script's saved version.
    pub version: u32,
}

x4::plain_struct!(CtxRecord { owner, script, klass, version });

/// A cue's MD record (C's join_md_rec): the keys keys.h fills (name, root, ordinal, state, activation) and the
/// capture's own fields.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct MdRecord {
    /// Its static cue's path key.
    pub name: u64,
    /// Its root instance's key (0: a static cue).
    pub root: u64,
    /// The capture's time field.
    pub time: u64,
    /// The activation time, as its bits.
    pub activation: u64,
    /// The capture's sequence field.
    pub seq: u32,
    /// The capture's kind field.
    pub kind: u32,
    /// The sub-cue path below the root (0: a root or a static cue).
    pub ordinal: u32,
    /// The cue's state (1 waiting, 2 active, 3 complete).
    pub state: u32,
}

x4::plain_struct!(MdRecord { name, root, time, activation, seq, kind, ordinal, state });

/// One slot of a key cache (C's join_key_cache): an address and its key; `at` 0 is a free slot.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct KeyCache {
    /// The root's or static cue's address.
    pub at: usize,
    /// Its key.
    pub key: u64,
}

/// A CUEI record (C's join_cuei_rec): the session's runtime ID of the cue the join save numbered `ordinal`.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct CueiRecord {
    /// The cue's runtime ID.
    pub runtime: u64,
    /// The save's ordinal of it.
    pub ordinal: u32,
    /// 0 (C's reserved field).
    pub reserved: u32,
}

/// A timed wake (C's join_wake_rec): the context's key, the node's due (bits), the wake reason and flags.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct WakeRecord {
    /// The owner's portable key.
    pub owner: u64,
    /// The script's key.
    pub script: u64,
    /// The node's due time, as its bits.
    pub due: u64,
    /// The owner's key class.
    pub klass: u32,
    /// The script's saved version.
    pub version: u32,
    /// The context's wake reason.
    pub reason: u32,
    /// The key's flags; 2: the context's own due differs; 4: its node is another.
    pub flags: u32,
}

/// A wake-vector entry (C's join_vec_rec): the context's key, the vector, its position and wake mask.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct VecRecord {
    /// The owner's portable key.
    pub owner: u64,
    /// The script's key.
    pub script: u64,
    /// The owner's key class.
    pub klass: u32,
    /// The script's saved version.
    pub version: u32,
    /// Which wake vector (0 or 1).
    pub vector: u32,
    /// Its position among the vector's contexts (holes skipped).
    pub position: u32,
    /// The context's wake mask.
    pub mask: u32,
    /// 0 (C's pad field).
    pub pad: u32,
}

/// An ID record (C's join_id_rec): a runtime ID, its portable key, its class and pad (created: 1 when the census
/// held its row).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct IdRecord {
    /// The runtime ID.
    pub runtime: u64,
    /// The portable key.
    pub portable: u64,
    /// WORLD_KEY_SAVED or WORLD_KEY_CREATED.
    pub klass: u32,
    /// IDS pad (see above).
    pub pad: u32,
}

/// A GONE record (C's join_gone_rec): a census row whose object is gone at T.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct GoneRecord {
    /// The row's portable key.
    pub portable: u64,
}

impl KeyCache {
    /// A free slot.
    pub const EMPTY: KeyCache = KeyCache { at: 0, key: 0 };
}

/// One cached pointer vector (C's join_vec_cache): the vector's address and a copy of its items.
#[derive(Clone, Copy)]
pub struct VecCache {
    /// The vector's address (0: a free slot).
    pub at: usize,
    /// The items as read (C's malloc block; None for an empty vector).
    pub items: Option<CBlock<usize>>,
    /// How many items.
    pub n: u32,
}

impl VecCache {
    /// A free slot.
    pub const EMPTY: VecCache = VecCache { at: 0, items: None, n: 0 };
}
