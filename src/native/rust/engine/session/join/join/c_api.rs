//! What the C unit sees of the join while C code still reads it (tools/dev/rust_shell.py), and what the join's Rust
//! takes from its kept C and its neighbours (the join's reader, the thread block, the fixture holders, the region
//! camera's keys, the traffic restart, crash notes). Every part but PORD and the shape hold stays C
//! (session/join/join/*.h, included through session/join/join_parts.h after the switch; join_shape_hold_admit in
//! shape_hold.h; the Lua methods in session/join/lua/join_kept_lua.h).
use x4::c::*;
use x4::crt::CBlock;
use x4::data::{body, image, pathing_manager};
use x4::{Address, CText, Row};

use super::orders_walk::CLASSES;
use super::state::STATE;
use super::{
    Classes, handover_mark, ids_map, imports_observe, packages_refuse, probe_keep, shapes_hold, shapes_reset,
    walk_orders, write_classes,
};

/// The join's reader (C's join_read: the guarded copy unless a test set another).
pub fn reader() -> Reader {
    Reader(reader_c())
}

/// A package's tables as C hands them over.
#[derive(Clone, Copy)]
pub struct Tables(*const JoinTables);

impl Tables {
    /// The GATE record's step T (C's t->gate.tick).
    pub fn tick(self) -> u64 {
        tables_tick_c(self.0)
    }

    /// The GATE record's game time at T, as its bits (t->gate.game).
    pub fn game_bits(self) -> u64 {
        tables_game_c(self.0)
    }

    /// The package's version (t->version).
    pub fn version(self) -> u32 {
        tables_version_c(self.0)
    }

    /// The ID records (t->nids).
    pub fn id_count(self) -> u32 {
        tables_nids_c(self.0)
    }

    /// ID record `i`'s class (t->ids[i].klass).
    pub fn id_class(self, i: u32) -> u32 {
        tables_id_klass_c(self.0, i)
    }

    /// ID record `i`'s portable key (t->ids[i].portable).
    pub fn id_portable(self, i: u32) -> u64 {
        tables_id_portable_c(self.0, i)
    }

    /// Whether the GATE record holds the session's view of any fixture actor (join_fixture_any(&t->gate)).
    pub fn fixture_any(self) -> bool {
        fixture_any_c(self.0) != 0
    }

    /// The session's view of fixture actor `a` at T (t->gate.fixture[a]).
    pub fn fixture_view(self, a: u32) -> u32 {
        fixture_view_c(self.0, a)
    }
}

/// WORLD_KEY_SAVED (world_identity.h): an ID record's class of a saved identity.
pub const KEY_SAVED: u32 = 0;
/// JOIN_PACKAGE_VERSION: this build's package version.
pub const PACKAGE_VERSION: u32 = 13;
/// JOIN_STRICT: the joiner's mode that refuses what it cannot carry.
pub const STRICT: c_int = 0;
/// SNAPSHOT_VIEW_NAV (session/snapshot_fixture.h): a view the joiner can bind.
pub const VIEW_NAV: u32 = 1;
/// SNAPSHOT_VIEW_DRIFT.
pub const VIEW_DRIFT: u32 = 2;
/// SNAPSHOT_VIEW_BARE.
pub const VIEW_BARE: u32 = 3;

/// Whether the join's loaded flag is set (join_rx.loaded).
pub fn rx_loaded() -> c_int {
    rx_loaded_c()
}

/// Whether the joiner was admitted (join_rx.admitted).
pub fn rx_admitted() -> c_int {
    rx_admitted_c()
}

/// The loaded package's version (join_rx.t.version).
pub fn rx_version() -> u32 {
    rx_version_c()
}

/// The loaded package's JOBE records (join_rx.t.njobe).
pub fn rx_njobe() -> u32 {
    rx_njobe_c()
}

/// The loaded package's ID records (join_rx.t.nids).
pub fn ids_count() -> u32 {
    ids_count_c()
}

/// ID record `i`'s runtime ID (join_rx.t.ids[i].runtime).
pub fn id_runtime(i: u32) -> u64 {
    id_runtime_c(i)
}

/// sizeof(join_id_rec).
pub fn id_record_bytes() -> usize {
    id_record_bytes_c()
}

/// The ID map's table (join_rx.idmap; NULL: none).
pub fn map_table() -> Address {
    map_table_c()
}

/// join_rx.idmap = `table`.
pub fn map_set(table: Address) {
    map_set_c(table);
}

/// The ID map's mask (join_rx.idmap_mask).
pub fn map_mask() -> u32 {
    map_mask_c()
}

/// join_rx.idmap_mask = `mask`.
pub fn map_mask_set(mask: u32) {
    map_mask_set_c(mask);
}

/// Slot `s`'s runtime ID (join_rx.idmap[s].runtime; 0: free).
pub fn map_runtime(s: u32) -> u64 {
    map_runtime_c(s)
}

/// Slot `s`'s class (join_rx.idmap[s].klass).
pub fn map_klass(s: u32) -> u32 {
    map_klass_c(s)
}

/// Slot `s`'s portable key (join_rx.idmap[s].portable).
pub fn map_portable(s: u32) -> u64 {
    map_portable_c(s)
}

/// ID record `i` copied into slot `s` (join_rx.idmap[s] = join_rx.t.ids[i]).
pub fn map_entry_put(s: u32, i: u32) {
    map_entry_put_c(s, i);
}

/// InterlockedIncrement64(&join_rx.imported).
pub fn imported_bump() {
    imported_bump_c();
}

/// InterlockedIncrement64(&join_rx.unmapped).
pub fn unmapped_bump() {
    unmapped_bump_c();
}

/// InterlockedIncrement64(&join_rx.mapped_saved).
pub fn mapped_saved_bump() {
    mapped_saved_bump_c();
}

/// InterlockedIncrement64(&join_rx.mapped_created).
pub fn mapped_created_bump() {
    mapped_created_bump_c();
}

/// InterlockedIncrement64(&join_rx.created_failures).
pub fn created_failed_bump() {
    created_failed_bump_c();
}

/// InterlockedIncrement64(&join_rx.unmapped_set_full).
pub fn set_full_bump() {
    set_full_bump_c();
}

/// InterlockedCompareExchange64(&join_rx.unmapped_ids[s], runtime, 0): the slot's prior value.
pub fn unmapped_claim(s: u32, runtime: u64) -> i64 {
    unmapped_claim_c(s, runtime)
}

/// The set's slot `s` (join_rx.unmapped_ids[s], a plain load).
pub fn unmapped_at(s: u32) -> u64 {
    unmapped_at_c(s)
}

/// jobs.h's join_jobe_hold.
pub fn jobe_hold() {
    jobe_hold_c();
}

/// Whether the created table takes entries (created_enabled() && its three tables).
pub fn created_ready() -> bool {
    created_ready_c() != 0
}

/// created_live_add(runtime, key, tick) under created_lock (exclusive): whether it was entered.
pub fn created_add(runtime: u64, key: u64, tick: u32) -> bool {
    created_lock_c();
    let ok = created_live_add_c(runtime, key, tick) != 0;
    created_unlock_c();
    ok
}

/// InterlockedIncrement64(&world_created_generation).
pub fn created_generation_bump() {
    created_generation_bump_c();
}

/// Whether a snapshot fixture is configured (snapshot_configured).
pub fn snapshot_configured() -> bool {
    snapshot_configured_c() != 0
}

/// Fixture actor `a`'s saved ID (snapshot_actors[a].saved).
pub fn fixture_actor_saved(a: u32) -> u64 {
    fixture_actor_saved_c(a)
}

/// A fixture view's name (snapshot_view_name).
pub fn view_name(view: u32) -> CText {
    view_name_c(view)
}

/// The admission's unpaired sample rows (join_rx.nrows).
pub fn row_count() -> u32 {
    row_count_c()
}

/// Row `i` (join_rx.rows[i]).
pub fn row_text(i: u32) -> CText {
    row_text_c(i)
}

/// Whether the UI thread asks (accept_ui()).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// Whether this client is a saver armed for step `tick` (join_cap.state == JOIN_ARMED && join_cap.tick == tick).
pub fn cap_armed_at(tick: u64) -> bool {
    cap_armed_c() != 0 && cap_tick_c() == tick
}

/// The step the gate issued last (stats.issued).
pub fn issued() -> u64 {
    issued_c()
}

/// The saver's Lua state replaced by `copy` (the old one freed), `length` bytes, `lines` lines.
pub fn cap_lua_set(copy: CBlock<u8>, length: usize, lines: u32) {
    cap_lua_free_c();
    cap_lua_store_c(copy.as_ptr().cast::<c_char>(), length, lines);
}

/// Whether this client is a joiner counting from its T (join_rx.based).
pub fn based() -> bool {
    rx_based_c() != 0
}

/// The joiner's T (join_rx.t.gate.tick).
pub fn base_tick() -> u64 {
    rx_base_tick_c()
}

/// The joiner's handover tick (join_rx.handover; all ones: none yet).
pub fn handover() -> u64 {
    rx_handover_c()
}

/// join_rx.handover = `tick`.
pub fn handover_set(tick: u64) {
    rx_handover_set_c(tick);
}

/// The octree's replay runs to `tick` (noct_join_replay_until).
pub fn replay_until_set(tick: u64) {
    replay_until_set_c(tick);
}

/// The relay's stand-in proposal (gate_proposal_any).
pub fn proposal_any() -> CText {
    proposal_any_c()
}

/// join_lua_put for C: the text as a slice only when not NULL and at most TEXT_MAX bytes (C reads no byte else).
fn lua_put_c(tick: u64, text: *const c_char, length: usize) -> c_int {
    let text = if text.is_null() || length > probe_keep::TEXT_MAX {
        None
    } else {
        Some(slice(text.cast::<u8>(), length))
    };
    flag(probe_keep::lua_put(tick, text))
}

/// X4's Body_UpdateShape(record, force) as C's join_shape_update holds it (a test sets its own).
pub type UpdateFn = extern "C" fn(Address, u8);

/// This thread's X4 block as C's join_shape_tls holds it (a test sets its own).
pub type ThreadBlockFn = extern "C" fn() -> Address;

/// X4's XPhys::Body_UpdateShape (C's join_shape_update_native: join_shape_update's value until a test sets one).
pub extern "C" fn update_native(record: Address, force: u8) {
    body::function::UPDATE_SHAPE.as_c_fn::<UpdateFn>()(record, force);
}

/// join_shape_update(record, force) (C calls it unchecked: a NULL ends the process).
pub fn shape_update(record: Address, force: u8) {
    STATE.shape_update.get().expect("join_shape_update")(record, force);
}

/// C's join_shape_tls(): the test's stand-in, else join_tls_block.
pub fn thread_block_now() -> Address {
    match STATE.shape_tls.get() {
        Some(test) => test(),
        None => tls_block_c(),
    }
}

/// The gate's tick length in game seconds (gate_tick_dt).
pub fn tick_dt() -> f64 {
    tick_dt_c()
}

/// ACTOR_CAPACITY: the actor slots of the fixture holders' table.
pub fn actor_capacity() -> u32 {
    actor_capacity_c()
}

/// SHAPE_RECORDS: the holders per actor.
pub fn shape_records() -> u32 {
    shape_records_c()
}

/// Whether the fixture holder of `actor`'s record `record` is set (C's shape_initialized[a][w].holder).
pub fn holder_set(actor: u32, record: u32) -> bool {
    holder_set_c(actor, record) != 0
}

/// Every fixture holder forgotten (C's memset of shape_initialized).
pub fn shape_holders_forget() {
    holders_forget_c();
}

/// Every object the region camera aligned forgotten (C's memset of rc_shape_keys).
pub fn shape_keys_forget() {
    keys_forget_c();
}

/// The world identity key of a runtime ID (world_identity_key; its class unused).
pub fn identity_key(runtime: u64) -> u64 {
    identity_key_c(runtime)
}

/// The region camera's first sight of `key` (rc_shape_key_first: > 0 the first, and it keeps the key).
pub fn shape_key_first(key: u64) -> i32 {
    key_first_c(key)
}

/// Every zone's mass traffic made anew at step `tick` (InterlockedExchange64 of tp_rebuild_tick).
pub fn rebuild_traffic_at(tick: i64) {
    rebuild_traffic_at_c(tick);
}

/// A crash-note row of `length` bytes (snprintf's count) from `buffer`: C's `if (n > 0) crash_note_write(row, n <
/// sizeof row ? n : sizeof row - 1)`.
pub fn crash_note(buffer: &[u8], length: usize) {
    if length > 0 {
        let length = length.min(buffer.len() - 1);
        crash_note_c(buffer.as_ptr().cast::<c_char>(), length as c_int);
    }
}

/// Classes written into C's v[4] and n[4] (a NULL table ends the process: C's writes fault there).
fn classes_put(v: *mut u32, n: *mut u32, classes: &Classes) {
    slice_mut(v, CLASSES).copy_from_slice(&classes.vtables);
    slice_mut(n, CLASSES).copy_from_slice(&classes.counts);
}

/// join_pord_walk for C: v and n zeroed first (C's memsets), the walk's classes written at its end.
fn walk_c(drop: c_int, v: *mut u32, n: *mut u32) -> i64 {
    classes_put(v, n, &Classes::default());
    let mut classes = Classes::default();
    let count = walk_orders(drop != 0, &mut classes);
    classes_put(v, n, &classes);
    count
}

/// join_pord_text for C: the classes of C's v[4] and n[4] into out.
fn text_c(out: *mut c_char, capacity: usize, v: *const u32, n: *const u32) {
    let mut classes = Classes::default();
    classes.vtables.copy_from_slice(slice(v, CLASSES));
    classes.counts.copy_from_slice(slice(n, CLASSES));
    write_classes(&mut Row::begin_c(out, capacity), capacity, &classes);
}

x4::c_api! {
    module "session/join/join" prefix x4join;
    state {
        join_pord_on: c_int = STATE.on;
        join_pord_count: u64 = STATE.count;
        join_pord_dropped: u64 = STATE.dropped;
        join_pord_vt: [u32; 4] = STATE.classes;
        join_pord_vtn: [u32; 4] = STATE.class_counts;
        join_shape_at: u64 = STATE.shape_at;
        join_shape_joiner: c_int = STATE.shape_joiner;
        join_shape_resets: u32 = STATE.shape_resets;
        join_shape_hold_on: c_int = STATE.shape_hold_on;
        join_shape_hold_calls: u64 = STATE.shape_hold_calls;
        join_shape_hold_forced: u64 = STATE.shape_hold_forced;
        join_shape_hold_held: u64 = STATE.shape_hold_held;
        join_shape_update: Option<extern "C" fn(Address, u8)> = STATE.shape_update;
        join_shape_tls: Option<extern "C" fn() -> Address> = STATE.shape_tls;
        join_shape_scene_test: [Address; 3] = STATE.shape_scene_test;
        join_boot_job_hold: c_int = STATE.boot_job_hold;
    }
    functions {
        fn join_pord_walk(drop: c_int, v: *mut u32, n: *mut u32) -> i64 = walk_c(drop, v, n);
        fn join_pord_text(out: *mut c_char, cap: usize, v: *const u32, n: *const u32) = text_c(out, cap, v, n);
        fn join_shape_forget() -> c_uint = shapes_reset::forget();
        fn join_shape_hold(completed: u64, now: f64, force: c_int) = shapes_hold::hold(completed, now, force);
        fn join_shape_reset(completed: u64) = shapes_reset::reset(completed);
        fn join_shape_hold_admit(s: *const JoinTables) = shapes_hold::hold_admit(Tables(s));
        fn join_idmap_build() -> c_int = flag(ids_map::build());
        fn join_import_active() -> c_int = flag(imports_observe::import_active());
        fn join_unmapped_note(runtime: u64) = imports_observe::unmapped_note(runtime);
        fn join_unmapped_has(runtime: u64) -> c_int = flag(imports_observe::unmapped_has(runtime));
        fn join_boot_frame() = imports_observe::boot_frame();
        fn join_import(saved: u64, runtime: u64, portable: &mut u64) -> c_int =
            imports_observe::import(saved, runtime, portable);
        fn join_config_refused(t: *const JoinTables, why: *mut c_char, cap: usize) -> c_int =
            flag(packages_refuse::config_refused(Tables(t), &mut Row::begin_c(why, cap)));
        fn join_version_refused(t: *const JoinTables, mode: c_int) -> c_int =
            flag(packages_refuse::version_refused(Tables(t), mode));
        fn join_version_name(version: u32) -> CText = packages_refuse::version_name(version);
        fn join_unpaired_row(i: c_uint) -> CText = packages_refuse::unpaired_row(i);
        fn join_lua_put(tick: u64, text: *const c_char, length: usize) -> c_int = lua_put_c(tick, text, length);
        fn join_own(source: u64, proposal: CText) -> CText = handover_mark::own(source, proposal);
        fn join_unsealed_ok(source: u64) -> c_int = flag(handover_mark::unsealed_ok(source));
        fn join_handover(tick: u64) -> c_int = flag(handover_mark::handover_mark(tick));
    }
    imports {
        fn reader_c() -> Option<extern "C" fn(*const void, *mut void, usize) -> c_int> = "join_read";
        fn tick_dt_c() -> f64 = "gate_tick_dt()";
        fn tls_block_c() -> Address = "join_tls_block()";
        fn actor_capacity_c() -> c_uint = "ACTOR_CAPACITY";
        fn shape_records_c() -> c_uint = "SHAPE_RECORDS";
        fn holder_set_c(a: c_uint, w: c_uint) -> c_int = "shape_initialized[a][w].holder != 0";
        fn holders_forget_c() = "(void)memset(shape_initialized, 0, sizeof(shape_initialized))";
        fn keys_forget_c() = "(void)memset((void *)rc_shape_keys, 0, sizeof(rc_shape_keys))";
        fn identity_key_c(runtime: u64) -> u64 = "world_identity_key(runtime, &(unsigned){0})";
        fn key_first_c(key: u64) -> c_int = "rc_shape_key_first(key)";
        fn rebuild_traffic_at_c(tick: i64) = "(void)InterlockedExchange64(&tp_rebuild_tick, (LONG64)tick)";
        fn crash_note_c(text: *const c_char, length: c_int) = "crash_note_write(text, length)";
        fn tables_tick_c(t: *const JoinTables) -> u64 = "t->gate.tick";
        fn tables_game_c(t: *const JoinTables) -> u64 = "t->gate.game";
        fn tables_version_c(t: *const JoinTables) -> u32 = "t->version";
        fn tables_nids_c(t: *const JoinTables) -> u32 = "t->nids";
        fn tables_id_klass_c(t: *const JoinTables, i: u32) -> u32 = "t->ids[i].klass";
        fn tables_id_portable_c(t: *const JoinTables, i: u32) -> u64 = "t->ids[i].portable";
        fn fixture_any_c(t: *const JoinTables) -> c_int = "join_fixture_any(&t->gate)";
        fn fixture_view_c(t: *const JoinTables, a: u32) -> u32 = "t->gate.fixture[a]";
        fn rx_loaded_c() -> c_int = "join_rx.loaded";
        fn rx_admitted_c() -> c_int = "join_rx.admitted";
        fn rx_version_c() -> u32 = "join_rx.t.version";
        fn rx_njobe_c() -> u32 = "join_rx.t.njobe";
        fn ids_count_c() -> u32 = "join_rx.t.nids";
        fn id_runtime_c(i: u32) -> u64 = "join_rx.t.ids[i].runtime";
        fn id_record_bytes_c() -> usize = "sizeof(join_id_rec)";
        fn map_table_c() -> Address = "(unsigned char *)join_rx.idmap";
        fn map_set_c(table: Address) = "(void)(join_rx.idmap = (join_id_rec *)table)";
        fn map_mask_c() -> u32 = "join_rx.idmap_mask";
        fn map_mask_set_c(mask: u32) = "(void)(join_rx.idmap_mask = mask)";
        fn map_runtime_c(s: u32) -> u64 = "join_rx.idmap[s].runtime";
        fn map_klass_c(s: u32) -> u32 = "join_rx.idmap[s].klass";
        fn map_portable_c(s: u32) -> u64 = "join_rx.idmap[s].portable";
        fn map_entry_put_c(s: u32, i: u32) = "(void)(join_rx.idmap[s] = join_rx.t.ids[i])";
        fn imported_bump_c() = "(void)InterlockedIncrement64(&join_rx.imported)";
        fn unmapped_bump_c() = "(void)InterlockedIncrement64(&join_rx.unmapped)";
        fn mapped_saved_bump_c() = "(void)InterlockedIncrement64(&join_rx.mapped_saved)";
        fn mapped_created_bump_c() = "(void)InterlockedIncrement64(&join_rx.mapped_created)";
        fn created_failed_bump_c() = "(void)InterlockedIncrement64(&join_rx.created_failures)";
        fn set_full_bump_c() = "(void)InterlockedIncrement64(&join_rx.unmapped_set_full)";
        fn unmapped_claim_c(s: u32, runtime: u64) -> i64 =
            "InterlockedCompareExchange64(&join_rx.unmapped_ids[s], (LONG64)runtime, 0)";
        fn unmapped_at_c(s: u32) -> u64 = "(uint64_t)join_rx.unmapped_ids[s]";
        fn jobe_hold_c() = "join_jobe_hold()";
        fn created_ready_c() -> c_int = "created_enabled() && created_live && created_by_runtime && created_by_id";
        fn created_lock_c() = "AcquireSRWLockExclusive(&created_lock)";
        fn created_unlock_c() = "ReleaseSRWLockExclusive(&created_lock)";
        fn created_live_add_c(runtime: u64, id: u64, tick: u32) -> c_int = "created_live_add(runtime, id, tick)";
        fn created_generation_bump_c() = "(void)InterlockedIncrement64(&world_created_generation)";
        fn snapshot_configured_c() -> c_int = "snapshot_configured";
        fn fixture_actor_saved_c(a: u32) -> u64 = "snapshot_actors[a].saved";
        fn view_name_c(view: u32) -> CText = "snapshot_view_name(view)";
        fn row_count_c() -> u32 = "join_rx.nrows";
        fn row_text_c(i: u32) -> CText = "join_rx.rows[i]";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn cap_armed_c() -> c_int = "join_cap.state == JOIN_ARMED";
        fn cap_tick_c() -> u64 = "join_cap.tick";
        fn issued_c() -> u64 = "stats.issued";
        fn cap_lua_free_c() = "free(join_cap.lua)";
        fn cap_lua_store_c(copy: *mut c_char, length: usize, lines: u32) =
            "(void)(join_cap.lua = copy, join_cap.lua_len = length, join_cap.nlua = lines)";
        fn rx_based_c() -> c_int = "join_rx.based";
        fn rx_base_tick_c() -> u64 = "join_rx.t.gate.tick";
        fn rx_handover_c() -> u64 = "join_rx.handover";
        fn rx_handover_set_c(tick: u64) = "(void)(join_rx.handover = tick)";
        fn replay_until_set_c(tick: u64) = "(void)(noct_join_replay_until = tick)";
        fn proposal_any_c() -> CText = "(const char *)gate_proposal_any";
    }
    constants {
        JOIN_PORD_MANAGER = pathing_manager::global::INSTANCE.rva;
        JOIN_PORD_LIST = pathing_manager::ORDERS;
        JOIN_PORD_LOCK = pathing_manager::ORDER_LOCK;
        JOIN_PORD_LOCK_IAT = image::global::IMPORT_ENTER_CRITICAL_SECTION.rva;
        JOIN_PORD_UNLOCK_IAT = pathing_manager::global::ORDER_UNLOCK_IMPORT.rva;
        JOIN_SHAPE_UPDATE = body::function::UPDATE_SHAPE.rva;
        JOIN_IDMAP_BITS = ids_map::MAP_BITS;
        JOIN_UNMAPPED_SET = imports_observe::UNMAPPED_SET;
        JOIN_PACKAGE_VERSION = PACKAGE_VERSION;
        JOIN_STRICT = STRICT;
        WORLD_KEY_SAVED = KEY_SAVED;
        SNAPSHOT_VIEW_NAV = VIEW_NAV;
        SNAPSHOT_VIEW_DRIFT = VIEW_DRIFT;
        SNAPSHOT_VIEW_BARE = VIEW_BARE;
    }
    opaque {
        type join_tables = JoinTables;
    }
}
