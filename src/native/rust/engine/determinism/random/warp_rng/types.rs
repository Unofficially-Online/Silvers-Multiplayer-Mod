//! Warp RNG's X4 sites, limits and records (C: determinism/random/warp_rng/types.h).
use core::ffi::CStr;

use x4::c::Opaque;

/// U::WarpEvent's Dispatch slot, entry 2 of its vtable (C's WR_ENTRY).
pub const ENTRY: u32 = 0x2baa8d0;
/// U::WarpEvent::Dispatch (C's WR_DISPATCH), its pinned length and digest.
pub const DISPATCH: u32 = 0x9aa290;
/// The bytes of Dispatch pinned (C's WR_DISPATCH_SIZE).
pub const DISPATCH_SIZE: u32 = 0xc8;
/// Dispatch's digest (C's WR_DISPATCH_SHA).
pub const DISPATCH_SHA: &CStr = c"521c91033742570080476acc3650f7b916bcc7726216f54d0fd152a52abb364a";
/// OnWarpEvent's record check, radius and safe-position call (C's WR_PLACE).
pub const PLACE: u32 = 0x6cf960;
/// Its pinned length (C's WR_PLACE_SIZE).
pub const PLACE_SIZE: u32 = 0x104;
/// Its digest (C's WR_PLACE_SHA).
pub const PLACE_SHA: &CStr = c"dacde89f262dbd7a6bfd7152231a26f9c59b254cd4221b084cdb275886d959c2";
/// The safe-position search's push direction, given or drawn (C's WR_DIRECTION).
pub const DIRECTION: u32 = 0x836ff3;
/// Its pinned length (C's WR_DIRECTION_SIZE).
pub const DIRECTION_SIZE: u32 = 0x13e;
/// Its digest (C's WR_DIRECTION_SHA).
pub const DIRECTION_SHA: &CStr = c"72acb12698119311549d768cef8ae340f9f38623b930c4d70e3c2c537d74aaff";
/// The out-of-line U::WarpEvent constructor (C's WR_CTOR).
pub const CTOR: u32 = 0x9a9d00;
/// Its length (C's WR_CTOR_SIZE).
pub const CTOR_SIZE: u32 = 0x17a;
/// The whole constructor's digest, checked before the patch (C's WR_CTOR_SHA).
pub const CTOR_SHA: &CStr = c"795761efaf244531268cb102685a18a944ed6b0631bc302f9cd6a3de38e49473";
/// The constructor's digest from byte 5 on, the bytes the patch leaves (C's WR_CTOR_TAIL_SHA).
pub const CTOR_TAIL_SHA: &CStr = c"3dddcfb71f432dcefb88382a28c6b5a96ecba740aa56af067279d7c0d4ce2805";
/// The thunk slot whose dispatch jump the constructor's patch reaches (C's WR_CTOR_THUNK).
pub const CTOR_THUNK: u32 = 2976;
/// The pair slot's dispatch jump, after its copied prologue and jump back (C's `thunk + WR_CTOR_THUNK + 32`).
pub const CTOR_DISPATCH_OFFSET: usize = 32;
/// The patch: `jmp rel32` (C's `patch[0] = 0xe9`).
pub const JUMP_OPCODE: u8 = 0xe9;
/// Its length.
pub const JUMP_LENGTH: usize = 5;
/// The gate poster's WarpEvent construction, its return RVA (C's WR_FRAME_SITE).
pub const FRAME_SITE: u32 = 0x5cf1cb;
/// The gate poster's product A*B, its copy and the call (C's WR_FRAME_BLOCK).
pub const FRAME_BLOCK: u32 = 0x5cf091;
/// Its pinned length (C's WR_FRAME_BLOCK_SIZE).
pub const FRAME_BLOCK_SIZE: u32 = 0x13a;
/// Its digest (C's WR_FRAME_BLOCK_SHA).
pub const FRAME_BLOCK_SHA: &CStr = c"f48bdaeb1ecd3538bde17180fa91a1fab463ac2deac9eaac8bd09a8490897eca";
/// U::Component::GetTransformRelativeTo (C's WR_GTRT).
pub const GTRT: u32 = 0x3db8a0;
/// Its pinned length (C's WR_GTRT_SIZE).
pub const GTRT_SIZE: u32 = 0x465;
/// Its digest (C's WR_GTRT_SHA).
pub const GTRT_SHA: &CStr = c"6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90";
/// The image's 9.00 size: a return address at or past it is not X4's (C's `X4R(ret) < 0x6fa9000u`).
pub const IMAGE_END: usize = 0x6fa9000;
/// A poster outside the image (C's `0xffffffffu`).
pub const SITE_OUTSIDE: u32 = u32::MAX;

/// Entries of the poster table (C's WR_POSTERS).
pub const POSTERS: usize = 4096;
/// The key's domain, "X4LWARPR" (C's WR_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c57_4152_5052;
/// Entries of the per-tick ordinal table (C's WR_ORDINALS); half of them are probed.
pub const ORDINALS: usize = 512;
/// Rows kept (C's WR_RING).
pub const RING: usize = 4096;
/// The gate's stop reason (C's WR_STOP_REASON).
pub const STOP_REASON: u32 = 143;
/// Watch records kept (C's WR_WATCH_RING).
pub const WATCH_RING: usize = 256;
/// The gate poster's stack bytes below its transform: its A, B and A*B (C's WR_FRAME_BYTES).
pub const FRAME_BYTES: usize = 0xc0;
/// Frame notes kept (C's WR_FRAMES).
pub const FRAMES: usize = 64;
/// The gate poster's positions noted (C's WR_RELS).
pub const RELS: usize = 5;
/// The objects of a frame note: ship, gate and their parents and grandparents.
pub const IDS: usize = 6;
/// A transform's bytes (GetTransformRelativeTo's answer, the event's transform, the placement record).
pub const TRANSFORM_BYTES: usize = 0x40;
/// The bytes the placement record's direction points at.
pub const POINTED_BYTES: usize = 16;

/// Mode: off (C's WR_OFF).
pub const OFF: i32 = 0;
/// Mode: the dispatch on its keyed word (C's WR_SPLIT).
pub const SPLIT: i32 = 1;
/// Mode: counts and rows only (C's WR_OBSERVE).
pub const OBSERVE: i32 = 2;
/// A warp's row (C's WR_ROW_WARP).
pub const ROW_WARP: u8 = 0;
/// A watched listener's row (C's WR_ROW_WATCH).
pub const ROW_WATCH: u8 = 1;
/// The boot phase whose frames are admitted (C's `boot_phase != 3`).
pub const PHASE_ADMITTED: i32 = 3;
/// actor_all_steps' answer when the steps are not known.
pub const UNKNOWN_DRAWS: u32 = u32::MAX;
/// The key's class: by saved ID (C's WORLD_KEY_SAVED).
pub const KEY_SAVED: u32 = 0;
/// The key's class: by created ID (C's WORLD_KEY_CREATED).
pub const KEY_CREATED: u32 = 1;
/// The key's class: none (C's WORLD_KEY_NONE).
pub const KEY_NONE: u32 = 2;

/// X4's WarpEvent::Dispatch (C's wr_fn): the event, the listener, its argument, the time.
pub type DispatchFn = extern "C" fn(Opaque, Opaque, Opaque, f64);
/// X4's WarpEvent constructor (C's wr_ctor_fn): event, target space, transform, record, two flags.
pub type CtorFn = extern "C" fn(Opaque, Opaque, Opaque, Opaque, u8, u8) -> Opaque;
/// GetTransformRelativeTo(a, out, time, b, flag) (C's wr_gtrt_fn).
pub type GtrtFn = extern "C" fn(Opaque, Opaque, f64, Opaque, u8) -> Opaque;

/// One row per admitted warp, or a watched listener's (C's wr_row_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct WarpRow {
    /// The tick.
    pub tick: u64,
    /// The listener's portable key (0: none).
    pub key: u64,
    /// The target space's portable key.
    pub space: u64,
    /// The caller's word.
    pub natural: u64,
    /// The word the dispatch started on.
    pub word: u64,
    /// The listener's warps so far in the tick.
    pub ordinal: u32,
    /// Generator steps in the dispatch (UNKNOWN_DRAWS when not known).
    pub draws: u32,
    /// The key's class.
    pub klass: u8,
    /// The placement record's first byte.
    pub flag: u8,
    /// 1 when the record gives a direction.
    pub direction: u8,
    /// 1 when the dispatch ran on the keyed word.
    pub keyed: u8,
    /// C's padding.
    pub pad0: [u8; 4],
    /// The event's time's bits.
    pub time: u64,
    /// The thread's game time's bits.
    pub now: u64,
    /// The target space's runtime ID.
    pub zone: u64,
    /// The tick the poster constructed the event in.
    pub posted: u64,
    /// The poster's return RVA (0: none).
    pub site: u32,
    /// The poster's thread class.
    pub thread: u8,
    /// ROW_WARP or ROW_WATCH.
    pub kind: u8,
    /// C's padding.
    pub pad1: [u8; 2],
    /// A watch row's record in the watch ring.
    pub watch: u32,
    /// C's tail padding.
    pub pad2: [u8; 4],
}
x4::plain_struct!(WarpRow {
    tick,
    key,
    space,
    natural,
    word,
    ordinal,
    draws,
    klass,
    flag,
    direction,
    keyed,
    pad0,
    time,
    now,
    zone,
    posted,
    site,
    thread,
    kind,
    pad1,
    watch,
    pad2
});

impl WarpRow {
    /// An empty row (C's memset).
    pub const ZERO: Self = Self {
        tick: 0,
        key: 0,
        space: 0,
        natural: 0,
        word: 0,
        ordinal: 0,
        draws: 0,
        klass: 0,
        flag: 0,
        direction: 0,
        keyed: 0,
        pad0: [0; 4],
        time: 0,
        now: 0,
        zone: 0,
        posted: 0,
        site: 0,
        thread: 0,
        kind: 0,
        pad1: [0; 2],
        watch: 0,
        pad2: [0; 4],
    };
}

/// A watched listener's warp, before the dispatch (C's wr_watch_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct WatchRecord {
    /// The event's transform.
    pub transform: [u8; TRANSFORM_BYTES],
    /// The placement record.
    pub record: [u8; TRANSFORM_BYTES],
    /// What the record's direction points at.
    pub pointed: [u8; POINTED_BYTES],
    /// The gate poster's frame bytes.
    pub frame: [u8; FRAME_BYTES],
    /// The listener relative to its parent.
    pub own: [u8; TRANSFORM_BYTES],
    /// The listener relative to its grandparent.
    pub up: [u8; TRANSFORM_BYTES],
    /// The gate poster's positions at the construction.
    pub rel: [[u8; 16]; RELS],
    /// The transform was read.
    pub has_transform: u8,
    /// The record was read.
    pub has_record: u8,
    /// The pointed bytes were read.
    pub has_pointed: u8,
    /// A frame note was taken.
    pub has_frame: u8,
    /// `own` was asked.
    pub has_own: u8,
    /// `up` was asked.
    pub has_up: u8,
    /// C's padding.
    pub pad0: [u8; 2],
    /// The parent's runtime ID.
    pub parent: u64,
    /// The grandparent's runtime ID.
    pub grand: u64,
    /// The frame note's runtime IDs.
    pub ids: [u64; IDS],
    /// Which of `rel` were asked.
    pub rel_mask: u32,
    /// C's tail padding.
    pub pad1: [u8; 4],
}
x4::plain_struct!(WatchRecord {
    transform,
    record,
    pointed,
    frame,
    own,
    up,
    rel,
    has_transform,
    has_record,
    has_pointed,
    has_frame,
    has_own,
    has_up,
    pad0,
    parent,
    grand,
    ids,
    rel_mask,
    pad1
});

impl WatchRecord {
    /// An empty record (C's memset).
    pub const ZERO: Self = Self {
        transform: [0; TRANSFORM_BYTES],
        record: [0; TRANSFORM_BYTES],
        pointed: [0; POINTED_BYTES],
        frame: [0; FRAME_BYTES],
        own: [0; TRANSFORM_BYTES],
        up: [0; TRANSFORM_BYTES],
        rel: [[0; 16]; RELS],
        has_transform: 0,
        has_record: 0,
        has_pointed: 0,
        has_frame: 0,
        has_own: 0,
        has_up: 0,
        pad0: [0; 2],
        parent: 0,
        grand: 0,
        ids: [0; IDS],
        rel_mask: 0,
        pad1: [0; 4],
    };
}

/// The gate poster's construction, noted for a watched dispatch (C's wr_frame_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct FrameNote {
    /// The event's address (0: free).
    pub event: usize,
    /// The tick.
    pub tick: u64,
    /// The stack bytes below the poster's transform.
    pub bytes: [u8; FRAME_BYTES],
    /// The positions at the construction.
    pub rel: [[u8; 16]; RELS],
    /// Which of `rel` were asked.
    pub rel_mask: u32,
    /// C's padding.
    pub pad0: [u8; 4],
    /// Ship, gate and their parents and grandparents (runtime IDs).
    pub ids: [u64; IDS],
}
x4::plain_struct!(FrameNote { event, tick, bytes, rel, rel_mask, pad0, ids });

impl FrameNote {
    /// A free note (C's memset).
    pub const ZERO: Self = Self {
        event: 0,
        tick: 0,
        bytes: [0; FRAME_BYTES],
        rel: [[0; 16]; RELS],
        rel_mask: 0,
        pad0: [0; 4],
        ids: [0; IDS],
    };
}

/// One listener's warps in the current tick (C's wr_slot_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct OrdinalSlot {
    /// The listener's portable key (0: free).
    pub key: u64,
    /// Its warps so far.
    pub count: u32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(OrdinalSlot { key, count, pad });

impl OrdinalSlot {
    /// A free slot.
    pub const ZERO: Self = Self { key: 0, count: 0, pad: [0; 4] };
}

/// Who constructed a warp event (C's wr_poster_t).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Poster {
    /// The event's address (0: free).
    pub event: usize,
    /// The tick.
    pub tick: u64,
    /// The constructor's caller, its return RVA (SITE_OUTSIDE outside the image).
    pub site: u32,
    /// The constructing thread's class.
    pub thread: u8,
    /// C's tail padding.
    pub pad: [u8; 3],
}
x4::plain_struct!(Poster { event, tick, site, thread, pad });

impl Poster {
    /// No poster (C's memset).
    pub const ZERO: Self = Self { event: 0, tick: 0, site: 0, thread: 0, pad: [0; 3] };
}

/// GetTransformRelativeTo's answer, 16-aligned as C's `out[0x40] __attribute__((aligned(16)))`.
#[repr(C, align(16))]
pub struct Aligned(pub [u8; TRANSFORM_BYTES]);
