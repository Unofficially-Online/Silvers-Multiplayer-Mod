//! Our own sizes (frames, rings, the watch list), the FNV-1a constants, the ring rows' mirrors.
use x4::Cell;

/// Frames a stack capture takes (C: ANIML_FRAMES).
pub const FRAMES: usize = 32;
/// The served posts' ring (C: ANIML_RING).
pub const RING: usize = 4096;
/// X4 return addresses kept per served post (C: ANIML_ROW_FRAMES; a diagnostic C build may raise it, the Rust
/// build keeps 8: the constants check refuses another value).
pub const ROW_FRAMES: usize = 8;
/// Listener classes kept per served post.
pub const ROW_CLASSES: usize = 4;
/// Listeners hashed per served post at most.
pub const LISTENERS_HASHED: usize = 64;
/// Watched objects at most (C: ANIMW_MAX).
pub const WATCH_MAX: usize = 8;
/// The set-state rows' ring (C: ANIMW_RING).
pub const WATCH_RING: usize = 8192;
/// Frames kept per set-state row.
pub const WATCH_FRAMES: usize = 8;
/// Parents walked up from a set-state's owner to a watched object.
pub const WATCH_DEPTH: u32 = 7;
/// A set-state row's scope under a cache build.
pub const SCOPE_CACHE_BUILD: u32 = 7;
/// FNV-1a's offset basis (the digest's start).
pub const FNV_OFFSET: u64 = 0xcbf2_9ce4_8422_2325;
/// FNV-1a's prime.
pub const FNV_PRIME: u64 = 0x0100_0000_01b3;

/// One served post (C's animl_row).
#[repr(C)]
pub struct ServedRow {
    /// The gate's tick.
    pub tick: Cell<u64>,
    /// The state's first word.
    pub state: Cell<u64>,
    /// The owner component's runtime ID (0 unreadable).
    pub owner: Cell<u64>,
    /// The view scope of the call.
    pub scope: Cell<u32>,
    /// The listeners waiting.
    pub count: Cell<u32>,
    /// The first four listeners' classes (vtable RVAs).
    pub classes: Cell<[u32; ROW_CLASSES]>,
    /// The call's X4 return addresses (9.00 RVAs), outermost last.
    pub frames: Cell<[u32; ROW_FRAMES]>,
}
x4::cell_struct!(ServedRow { tick, state, owner, scope, count, classes, frames });

impl ServedRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            state: Cell::new(0),
            owner: Cell::new(0),
            scope: Cell::new(0),
            count: Cell::new(0),
            classes: Cell::new([0; ROW_CLASSES]),
            frames: Cell::new([0; ROW_FRAMES]),
        }
    }
}

/// One watched set-state (C's animw_row).
#[repr(C)]
pub struct WatchRow {
    /// The gate's tick.
    pub tick: Cell<u64>,
    /// The owner component's runtime ID.
    pub owner: Cell<u64>,
    /// The state's first word.
    pub state: Cell<u64>,
    /// view_ui_scope's, 7 under a cache build, 0 the simulation's own.
    pub scope: Cell<u32>,
    /// The call's X4 return addresses (9.00 RVAs).
    pub frames: Cell<[u32; WATCH_FRAMES]>,
}
x4::cell_struct!(WatchRow { tick, owner, state, scope, frames });

impl WatchRow {
    /// An empty row.
    pub const fn new() -> Self {
        Self {
            tick: Cell::new(0),
            owner: Cell::new(0),
            state: Cell::new(0),
            scope: Cell::new(0),
            frames: Cell::new([0; WATCH_FRAMES]),
        }
    }
}
