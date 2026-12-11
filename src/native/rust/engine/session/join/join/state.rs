//! What the join keeps in Rust so far: PORD's switch and counts, the shape refresh and hold, the boot job hold, the
//! keys' caches. The UI thread sets the switches and T (join/c_kept_lua.h); the admission and the step boundary
//! (main thread) walk, hold, forget and count; the status row reads them. The capture (main thread) and the
//! admission fill and reset the key caches.
use core::sync::atomic::AtomicI32;

use x4::c::{c_int, c_uint};
use x4::thread::Handle;
use x4::{Address, Cell};

use super::c_api::{ThreadBlockFn, UpdateFn, update_native};
use super::contexts_list::CtxCheck;
use super::events_hold::HELD_CLASSES;
use super::orders_walk::CLASSES;
use super::types::{KeyCache, ROOTS, VECS, VecCache};
use x4::crt::CBlock;

/// The physics scenes the hold walks (C's 3).
pub const SCENES: usize = 3;

/// The module's state (C's join_pord_* of session/join/join/path_orders.h and join_shape_* of shape_hold.h).
#[repr(C, align(16))]
pub struct State {
    /// native_gate_join_porders: the joiner drops the Path orders its load queued.
    pub on: Cell<c_int>,
    /// The joiner's queued orders at the admission's end (all ones: the list was unreadable).
    pub count: Cell<u64>,
    /// Orders destroyed by the drop.
    pub dropped: Cell<u64>,
    /// The joiner's commonest order classes: vtables as 9.00 RVAs (0 = none).
    pub classes: Cell<[u32; CLASSES]>,
    /// How many orders of each class.
    pub class_counts: Cell<[u32; CLASSES]>,
    /// native_gate_join_shape_refresh: the T whose boundary after T+1 forgets the shapes (0: none).
    pub shape_at: Cell<u64>,
    /// 1 on a joiner (its T comes from its package).
    pub shape_joiner: Cell<c_int>,
    /// Shape resets done.
    pub shape_resets: Cell<u32>,
    /// native_gate_join_shape_hold: every compound from the poses of T through T+1.
    pub shape_hold_on: Cell<c_int>,
    /// Holds done.
    pub shape_hold_calls: Cell<u64>,
    /// Bodies the joiner's holds refreshed.
    pub shape_hold_forced: Cell<u64>,
    /// Holders whose due time the holds pushed.
    pub shape_hold_held: Cell<u64>,
    /// X4's Body_UpdateShape (a test sets its own).
    pub shape_update: Cell<Option<UpdateFn>>,
    /// This thread's X4 block: a test's stand-in; None: join_tls_block (C's default value).
    pub shape_tls: Cell<Option<ThreadBlockFn>>,
    /// A test's physics scenes (NULL: the scene X4's global holds).
    pub shape_scene_test: Cell<[Address; SCENES]>,
    /// join_boot_job_hold: hold the job engine in the joiner's boot frames (off: holding all of Init made the first
    /// pass spawn objects apart).
    pub boot_job_hold: Cell<c_int>,
    /// Why join_ctx_key refused the last context it refused.
    pub ctx_check: Cell<CtxCheck>,
    /// The cached pointer vectors (C's join_vecs).
    pub vecs: Cell<[VecCache; VECS]>,
    /// The next vector slot to replace (C's join_vecs_next; taken modulo VECS).
    pub vecs_next: Cell<u32>,
    /// Root instances' keys by address (C's join_roots).
    pub roots: Cell<[KeyCache; ROOTS]>,
    /// Static cues' path keys by address (C's join_statics; admit_ai_md.h looks names up in it).
    pub statics: Cell<[KeyCache; ROOTS]>,
    /// The script value table's nodes the last CUEI capture walked.
    pub cuei_seen: Cell<u32>,
    /// Of them, the ones that were no live cue entry.
    pub cuei_other: Cell<u32>,
    /// The CUEI records the last saver's capture carried (saver.h sets it).
    pub cuei_cap: Cell<u32>,
    /// A test's table header (NULL: X4's table).
    pub cuei_table_test: Cell<Address>,
    /// The capture site that refused, numbered in source order (C's join_cap_site; the saver's failure detail).
    pub cap_site: Cell<u32>,
    /// The joiner's created rows the session's census held (join_row_keys; C's malloc block).
    pub rows: Cell<Option<CBlock<u64>>>,
    /// How many.
    pub row_count: Cell<u32>,
    /// The package's IDS table they were built from.
    pub row_from: Cell<Address>,
    /// Its record count then.
    pub row_from_n: Cell<u32>,
    /// Raw save deletes started (join_raw_deletes; Interlocked).
    pub raw_deletes: AtomicI32,
    /// Raw save deletes done (join_raw_deletes_done; Interlocked, on the delete threads).
    pub raw_deletes_done: AtomicI32,
    /// native_gate_join_bootev_session: a kept event goes back only when the session's EVQT names it due at T.
    pub bootev_session_on: Cell<c_int>,
    /// Kept events the session filter destroyed at the last repost.
    pub bootev_session_dropped: Cell<u32>,
    /// native_gate_join_mute_load_npcs: the load's own NPC created events are not heard and not posted again.
    pub mute_load_npcs_on: Cell<c_int>,
    /// NPC created events the last repost destroyed.
    pub npc_dropped: Cell<u32>,
    /// native_gate_join_hold_fire: a joiner's weapons make no shot between the load and the admission.
    pub hold_fire_on: Cell<c_int>,
    /// native_gate_join_hold_bullets: a joiner's bullets do not move between the load and the admission.
    pub hold_bullets_on: Cell<c_int>,
    /// First references the last repost gave back.
    pub bootev_released: Cell<u32>,
    /// The event classes (9.00 RVAs) the session had due at T: the boot event hold keeps theirs (the load sets them).
    pub bootev_classes: Cell<[u32; HELD_CLASSES]>,
    /// How many of them are set.
    pub bootev_class_count: Cell<c_uint>,
    /// native_gate_join_hold_all_events: the hold keeps every due event of any class (the UI thread sets it).
    pub bootev_all: Cell<c_int>,
    /// The boot event pass calls' own rel32 (the load's install keeps them; the restore puts them back).
    pub bootev_original: Cell<[i32; 2]>,
    /// The rel32 to the hold's thunk slot each call was given.
    pub bootev_patched: Cell<[i32; 2]>,
    /// 1 per boot event pass call aimed at the hold (status bootev_inst=).
    pub bootev_installed: Cell<[c_int; 2]>,
    /// The PropagateCacheFlags calls' own rel32 (the admission's install keeps them).
    pub pcf_original: Cell<[i32; 5]>,
    /// The rel32 to the keep-stamps slot each call was given.
    pub pcf_patched: Cell<[i32; 5]>,
    /// 1 per PropagateCacheFlags call aimed at the keep-stamps hold.
    pub pcf_installed: Cell<[c_int; 5]>,
    /// The PropagateCacheFlags sites ever taken, one bit each (never cleared, as C's).
    pub pcf_mask: Cell<c_uint>,
    /// The call of JobEngine::Init's own rel32 (the load's install keeps it).
    pub jobinit_original: Cell<i32>,
    /// The rel32 to the slot it was given.
    pub jobinit_patched: Cell<i32>,
    /// 1 while the call goes through join_job_init (status jobinit_inst=).
    pub jobinit_installed: Cell<c_int>,
    /// The package's writer thread while it runs (C's join_writer_thread; the step boundary closes it).
    pub writer_thread: Cell<Option<Handle>>,
    /// The writer thread's whole job in microseconds: gzip, build, write and hash (status write_ms=).
    pub write_us: Cell<u64>,
    /// Of it, the raw save's gzip in microseconds (status gzip_ms=).
    pub gzip_us: Cell<u64>,
    /// Tests: their own 11 bytes in place of X4's deflate level site, written without a protection change (C's
    /// psave_level_test); NULL: X4's code.
    pub level_test: Cell<Address>,
    /// gate.join_save_level: the join save's deflate level 1-9; 0: X4's own (C's join_save_level).
    pub save_level: Cell<c_int>,
    /// Join saves made at their level (C's join_level_saves).
    pub level_saves: Cell<c_uint>,
    /// Join saves at X4's own level because the site did not hold the expected bytes (C's join_level_missing).
    pub level_missing: Cell<c_uint>,
}

/// The one state.
pub static STATE: State = State {
    on: Cell::new(0),
    count: Cell::new(0),
    dropped: Cell::new(0),
    classes: Cell::new([0; CLASSES]),
    class_counts: Cell::new([0; CLASSES]),
    shape_at: Cell::new(0),
    shape_joiner: Cell::new(0),
    shape_resets: Cell::new(0),
    shape_hold_on: Cell::new(0),
    shape_hold_calls: Cell::new(0),
    shape_hold_forced: Cell::new(0),
    shape_hold_held: Cell::new(0),
    shape_update: Cell::new(Some(update_native)),
    shape_tls: Cell::new(None),
    shape_scene_test: Cell::new([Address::NULL; SCENES]),
    boot_job_hold: Cell::new(0),
    ctx_check: Cell::new(CtxCheck::None),
    vecs: Cell::new([VecCache::EMPTY; VECS]),
    vecs_next: Cell::new(0),
    roots: Cell::new([KeyCache::EMPTY; ROOTS]),
    statics: Cell::new([KeyCache::EMPTY; ROOTS]),
    cuei_seen: Cell::new(0),
    cuei_other: Cell::new(0),
    cuei_cap: Cell::new(0),
    cuei_table_test: Cell::new(Address::NULL),
    cap_site: Cell::new(0),
    rows: Cell::new(None),
    row_count: Cell::new(0),
    row_from: Cell::new(Address::NULL),
    row_from_n: Cell::new(0),
    raw_deletes: AtomicI32::new(0),
    raw_deletes_done: AtomicI32::new(0),
    bootev_session_on: Cell::new(0),
    bootev_session_dropped: Cell::new(0),
    mute_load_npcs_on: Cell::new(0),
    npc_dropped: Cell::new(0),
    hold_fire_on: Cell::new(0),
    hold_bullets_on: Cell::new(0),
    bootev_released: Cell::new(0),
    bootev_classes: Cell::new([0; HELD_CLASSES]),
    bootev_class_count: Cell::new(0),
    bootev_all: Cell::new(0),
    bootev_original: Cell::new([0; 2]),
    bootev_patched: Cell::new([0; 2]),
    bootev_installed: Cell::new([0; 2]),
    pcf_original: Cell::new([0; 5]),
    pcf_patched: Cell::new([0; 5]),
    pcf_installed: Cell::new([0; 5]),
    pcf_mask: Cell::new(0),
    jobinit_original: Cell::new(0),
    jobinit_patched: Cell::new(0),
    jobinit_installed: Cell::new(0),
    writer_thread: Cell::new(None),
    write_us: Cell::new(0),
    gzip_us: Cell::new(0),
    level_test: Cell::new(Address::NULL),
    save_level: Cell::new(0),
    level_saves: Cell::new(0),
    level_missing: Cell::new(0),
};
