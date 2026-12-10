//! What the C unit sees of the join while C code still reads it (tools/dev/rust_shell.py), and what the join's Rust
//! takes from its kept C and its neighbours (the join's reader, the thread block, the fixture holders, the region
//! camera's keys, the traffic restart, crash notes, the refusal note, the test seams). The parts not in Rust stay C
//! (session/join/join/*.h, included through session/join/join_parts.h after the switch; the refusal notes of
//! keys.h, variadic, in both builds; the Lua methods in session/join/lua/join_kept_lua.h).
use core::ffi::c_void;
use x4::c::*;
use x4::crt::CBlock;
use x4::data::{
    ai_director, ai_script_context, ai_wake_tree, body, cue, event, image, md_scheduler, pathing_manager,
    script_value_table,
};
use x4::{Address, CText, Row};

use super::orders_walk::CLASSES;
use super::state::STATE;
use super::types::{
    CtxRecord, CueiRecord, GoneRecord, IdRecord, KeyCache, MdRecord, ROOTS, VecRecord, WakeRecord,
};
use super::{
    Classes, contexts_capture, contexts_list, cues_capture, cues_name, cues_ordinal, events_repost,
    files_hash, files_read, files_write, handover_mark, identities_capture, ids_map, imports_observe,
    keys_cache, modules_audit, packages_refuse, probe_keep, raws_delete, saves_compress, shapes_hold,
    shapes_reset, walk_orders, write_classes,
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

/// The engine's pointers as C hands them over (C's const join_engine *; tests build their own).
#[derive(Clone, Copy)]
pub struct Engine(*const JoinEngine);

impl Engine {
    /// AIScriptContext's vtable (e->ctx_vtable).
    pub fn ctx_vtable(self) -> usize {
        engine_ctx_vtable_c(self.0)
    }

    /// MD cue's vtable (e->cue_vtable).
    pub fn cue_vtable(self) -> usize {
        engine_cue_vtable_c(self.0)
    }

    /// The address of the context list's head pointer (e->ctx_head).
    pub fn ctx_head(self) -> usize {
        engine_ctx_head_c(self.0)
    }

    /// The address of the context list's tail pointer (e->ctx_tail).
    pub fn ctx_tail(self) -> usize {
        engine_ctx_tail_c(self.0)
    }
}

/// WORLD_KEY_NONE (world_identity.h): no key class (a context without an owner).
pub const KEY_NONE: u32 = 2;
/// JOIN_MAX_RECORDS: our bound on any table's records.
pub const MAX_RECORDS: u32 = 4_000_000;

/// The refusal note (C's join_fault) written anew by `body`, as join_note's vsnprintf over the whole buffer; false
/// (join_note's 0, which C's callers return).
pub fn note(body: impl FnOnce(&mut Row<'_>)) -> bool {
    let mut row = Row::begin_c(fault_c(), fault_bytes_c());
    body(&mut row);
    false
}

/// The portable key of a runtime ID and its class (C's join_key: world_identity_key unless a test set another).
pub fn owner_key(runtime: u64, klass: &mut u32) -> u64 {
    join_key_c(runtime, klass)
}

/// The script key of a context (C's join_script: ai_script's unless a test set another; 0 unreadable).
pub fn script_key(ctx: usize) -> u64 {
    join_script_c(ctx)
}

/// A vector's `bytes` of items at `begin` read into `items` by the join's reader.
pub fn vector_items_read(begin: usize, items: CBlock<usize>, bytes: u32) -> bool {
    items_read_c(begin, items.as_ptr(), bytes) != 0
}

/// determinism/scripts/md/cue_name.h's path of the static cue `s` (cue_path_with over the join's reader), with
/// `text` its path text; its key, or None with the refusal note holding cue_path_text's why.
pub fn cue_path(vtable: usize, s: usize, text: Option<&mut [u8]>) -> Option<u64> {
    let mut key: u64 = 0;
    let found = match text {
        Some(text) => cue_path_c(vtable, s, text.as_mut_ptr().cast::<c_char>(), text.len(), &mut key),
        None => cue_path_c(vtable, s, core::ptr::null_mut(), 0, &mut key),
    };
    (found != 0).then_some(key)
}

/// A package's tables C hands over to be written (C's join_tables *).
#[derive(Clone, Copy)]
pub struct TablesOut(*mut JoinTables);

impl TablesOut {
    /// The MODULES section freed and emptied (free(t->modules); modules NULL; modules_len 0; nmodules 0).
    pub fn modules_clear(self) {
        tables_modules_clear_c(self.0);
    }

    /// ++t->nmodules.
    pub fn modules_count_bump(self) {
        tables_modules_bump_c(self.0);
    }

    /// The section's text: t->modules = the block (C frees it; None: NULL), t->modules_len = `length`.
    pub fn modules_set(self, data: Option<CBlock<u8>>, length: usize) {
        let data = data.map_or(core::ptr::null_mut(), CBlock::as_ptr);
        tables_modules_set_c(self.0, data.cast::<c_char>(), length);
    }

    /// t->gate.unsupported = `bad`.
    pub fn unsupported_set(self, bad: u32) {
        tables_unsupported_set_c(self.0, bad);
    }

    /// The CUEI records (t->ncuei).
    pub fn cuei_count(self) -> u32 {
        tables_ncuei_c(self.0)
    }

    /// t->ncuei = `count`.
    pub fn cuei_count_set(self, count: u32) {
        tables_ncuei_set_c(self.0, count);
    }

    /// Room for one more CUEI record (state.h's join_grow on t->cuei, t->ncuei and the caller's `cap`: doubling
    /// from 256 by realloc, at most JOIN_MAX_RECORDS): false when it cannot grow (the block unchanged).
    pub fn cuei_grow(self, cap: &mut u32) -> bool {
        tables_cuei_grow_c(self.0, cap) != 0
    }

    /// t->cuei[i] = `record` (inside the block the capture grew).
    pub fn cuei_put(self, i: u32, record: CueiRecord) {
        slice_mut(tables_cuei_c(self.0), i as usize + 1)[i as usize] = record;
    }

    /// `body` over t's t->ncuei CUEI records.
    pub fn cuei_with<R>(self, body: impl FnOnce(&mut [CueiRecord]) -> R) -> R {
        body(slice_mut(tables_cuei_c(self.0), tables_ncuei_c(self.0) as usize))
    }
}

/// Whether the audited module `name` is armed (C's flag in join_audit's table; an unknown name ends the process).
pub fn module_armed(name: &str) -> bool {
    let armed = match name {
        "world_identities" => armed_world_identities_c(),
        "created_identities" => armed_created_identities_c(),
        "portable_created" => armed_portable_created_c(),
        "runtime_ids" => armed_runtime_ids_c(),
        "ai_wait_rng" => armed_ai_wait_rng_c(),
        "md_resume_rng" => armed_md_resume_rng_c(),
        "ai_schedule" => armed_ai_schedule_c(),
        "boot_hold" => armed_boot_hold_c(),
        "md_timed_rng" => armed_md_timed_rng_c(),
        "script_rng" => armed_script_rng_c(),
        "find_order" => armed_find_order_c(),
        "region_rng" => armed_region_rng_c(),
        "spawn_rng" => armed_spawn_rng_c(),
        "gravidar_deadlines" => armed_gravidar_deadlines_c(),
        "speech_time" => armed_speech_time_c(),
        "event_order" => armed_event_order_c(),
        "event_rng" => armed_event_rng_c(),
        "attention" => armed_attention_c(),
        "nav" => armed_nav_c(),
        "nav_cadence" => armed_nav_cadence_c(),
        "nav_player" => armed_nav_player_c(),
        "nav_octree" => armed_nav_octree_c(),
        "nav_mesh" => armed_nav_mesh_c(),
        "mass_traffic" => armed_mass_traffic_c(),
        "character_play" => armed_character_play_c(),
        "region_camera" => armed_region_camera_c(),
        "view_points" => armed_view_points_c(),
        "hybrid" => armed_hybrid_c(),
        "travel" => armed_travel_c(),
        "path_parallel" => armed_path_parallel_c(),
        "travel_snapshot" => armed_travel_snapshot_c(),
        "path_determinism" => armed_path_determinism_c(),
        "pilot" => armed_pilot_c(),
        "command_order" => armed_command_order_c(),
        "bullet_cadence" => armed_bullet_cadence_c(),
        "speak_timer" => armed_speak_timer_c(),
        "render_rng" => armed_render_rng_c(),
        "weapon_fire" => armed_weapon_fire_c(),
        "engine_rng" => armed_engine_rng_c(),
        "build_rng" => armed_build_rng_c(),
        "ship_sound" => armed_ship_sound_c(),
        "player_timer" => armed_player_timer_c(),
        "hazard_check" => armed_hazard_check_c(),
        "warp_rng" => armed_warp_rng_c(),
        "tempzone_order" => armed_tempzone_order_c(),
        "gravidar_wide" => armed_gravidar_wide_c(),
        "supply_rows" => armed_supply_rows_c(),
        "ui_lazy" => armed_ui_lazy_c(),
        "portable_math" => armed_portable_math_c(),
        "exact_reciprocal" => armed_exact_reciprocal_c(),
        "fp_env" => armed_fp_env_c(),
        "decimal" => armed_decimal_c(),
        "path_budget" => armed_path_budget_c(),
        "path_transforms" => armed_path_transforms_c(),
        "body_pose" => armed_body_pose_c(),
        "supply_wants" => armed_supply_wants_c(),
        "loadout_order" => armed_loadout_order_c(),
        "order_canon" => armed_order_canon_c(),
        "pick_order" => armed_pick_order_c(),
        "macro_arena" => armed_macro_arena_c(),
        "economy_load" => armed_economy_load_c(),
        "fp_redirect" => armed_fp_redirect_c(),
        "physics_trace" => armed_physics_trace_c(),
        "shape_order" => armed_shape_order_c(),
        "radar" => armed_radar_c(),
        "gravidar" => armed_gravidar_c(),
        "interrupt" => armed_interrupt_c(),
        "damage" => armed_damage_c(),
        "contact" => armed_contact_c(),
        "ai" => armed_ai_c(),
        "agent" => armed_agent_c(),
        "ship" => armed_ship_c(),
        "weapon" => armed_weapon_c(),
        "params" => armed_params_c(),
        "velocity" => armed_velocity_c(),
        "shape" => armed_shape_c(),
        "bullet" => armed_bullet_c(),
        "death" => armed_death_c(),
        "mass" => armed_mass_c(),
        "flight" => armed_flight_c(),
        "spline" => armed_spline_c(),
        _ => unreachable!("join_audit: no module {name}"),
    };
    armed != 0
}

/// Whether runtime_ids sets the IDs (rid_mode == RID_SET: its status is serialized then).
pub fn runtime_ids_set() -> bool {
    rid_set_c() != 0
}

/// The next node of an X4 event-queue tree in order (join_world/events.h's join_evq_next; NULL: none).
pub fn event_next(node: Address) -> Address {
    evq_next_c(node)
}

/// The package's CUEI records (join_rx.t.ncuei).
pub fn rx_cuei_count() -> u32 {
    rx_ncuei_c()
}

/// CUEI record `i`'s ordinal (join_rx.t.cuei[i].ordinal).
pub fn rx_cuei_ordinal(i: u32) -> u32 {
    rx_cuei_ordinal_c(i)
}

/// CUEI record `i`'s runtime ID (join_rx.t.cuei[i].runtime).
pub fn rx_cuei_runtime(i: u32) -> u64 {
    rx_cuei_runtime_c(i)
}

impl Engine {
    /// AIDirector (e->director).
    pub fn director(self) -> Address {
        engine_director_c(self.0)
    }

    /// The MD scheduler (e->scheduler).
    pub fn scheduler(self) -> Address {
        engine_scheduler_c(self.0)
    }

    /// The MD sequence counter's address (e->md_seq).
    pub fn md_sequence(self) -> Address {
        engine_md_seq_c(self.0)
    }
}

/// The GATE record C hands over (C's const join_gate_rec *).
#[derive(Clone, Copy)]
pub struct Gate(*const JoinGate);

impl Gate {
    /// The fixture actors it has a view for (C's 12).
    pub fn fixture_actors(self) -> u32 {
        gate_fixture_count_c(self.0)
    }

    /// The session's view of fixture actor `a` (g->fixture[a]).
    pub fn fixture_view(self, a: u32) -> u32 {
        gate_fixture_c(self.0, a)
    }
}

impl TablesOut {
    /// JOIN_PUSH of `r` on t's CTX records with the caller's `cap` (state.h's join_grow): false when it cannot grow.
    pub fn ctx_push(self, cap: &mut u32, r: &CtxRecord) -> bool {
        tables_ctx_push_c(self.0, cap, r) != 0
    }

    /// t->nctx.
    pub fn ctx_count(self) -> u32 {
        tables_nctx_c(self.0)
    }

    /// `body` over t's CTX records.
    pub fn ctx_with<R>(self, body: impl FnOnce(&mut [CtxRecord]) -> R) -> R {
        body(slice_mut(tables_ctx_c(self.0), tables_nctx_c(self.0) as usize))
    }

    /// t->gate.ctx_count and t->gate.ambiguous.
    pub fn gate_ctx_set(self, count: u32, ambiguous: u32) {
        tables_gate_ctx_set_c(self.0, count, ambiguous);
    }

    /// JOIN_PUSH on t's WAKE records.
    pub fn wake_push(self, cap: &mut u32, r: &WakeRecord) -> bool {
        tables_wake_push_c(self.0, cap, r) != 0
    }

    /// t->nwake.
    pub fn wake_count(self) -> u32 {
        tables_nwake_c(self.0)
    }

    /// t->gate.wake_count.
    pub fn gate_wake_count_set(self, count: u32) {
        tables_gate_wake_set_c(self.0, count);
    }

    /// t->gate.vec_index.
    pub fn gate_vec_index_set(self, index: u32) {
        tables_gate_vec_index_set_c(self.0, index);
    }

    /// JOIN_PUSH on t's VEC records.
    pub fn vec_push(self, cap: &mut u32, r: &VecRecord) -> bool {
        tables_vec_push_c(self.0, cap, r) != 0
    }

    /// t->gate.vec0 (vector 0) or vec1.
    pub fn gate_vec_set(self, v: u32, count: u32) {
        tables_gate_vec_set_c(self.0, v, count);
    }

    /// JOIN_PUSH on t's MD records.
    pub fn md_push(self, cap: &mut u32, r: &MdRecord) -> bool {
        tables_md_push_c(self.0, cap, r) != 0
    }

    /// t->nmd.
    pub fn md_count(self) -> u32 {
        tables_nmd_c(self.0)
    }

    /// t->gate.md_seq.
    pub fn gate_md_seq_set(self, sequence: u32) {
        tables_gate_md_seq_set_c(self.0, sequence);
    }

    /// ++t->gate.md_void.
    pub fn gate_md_void_bump(self) {
        tables_gate_md_void_bump_c(self.0);
    }

    /// t->gate.md_count.
    pub fn gate_md_count_set(self, count: u32) {
        tables_gate_md_count_set_c(self.0, count);
    }

    /// t->gate.md_release and md_queued.
    pub fn gate_md_lists_set(self, release: u32, queued: u32) {
        tables_gate_md_lists_set_c(self.0, release, queued);
    }

    /// JOIN_PUSH on t's IDS records.
    pub fn ids_push(self, cap: &mut u32, r: &IdRecord) -> bool {
        tables_ids_push_c(self.0, cap, r) != 0
    }

    /// t->nids.
    pub fn ids_count(self) -> u32 {
        tables_nids_out_c(self.0)
    }

    /// `body` over t's IDS records.
    pub fn ids_with<R>(self, body: impl FnOnce(&mut [IdRecord]) -> R) -> R {
        body(slice_mut(tables_ids_c(self.0), tables_nids_out_c(self.0) as usize))
    }

    /// t->gate.created_live.
    pub fn gate_created_live_set(self, count: u32) {
        tables_gate_created_live_set_c(self.0, count);
    }

    /// t->gate.identities and created_generation.
    pub fn gate_identities_set(self, count: u32, generation: u64) {
        tables_gate_identities_set_c(self.0, count, generation);
    }

    /// JOIN_PUSH on t's GONE records.
    pub fn gone_push(self, cap: &mut u32, r: &GoneRecord) -> bool {
        tables_gone_push_c(self.0, cap, r) != 0
    }

    /// `body` over t's GONE records.
    pub fn gone_with<R>(self, body: impl FnOnce(&mut [GoneRecord]) -> R) -> R {
        body(slice_mut(tables_gone_c(self.0), tables_ngone_c(self.0) as usize))
    }
}

/// More fields after the refusal note (C's join_note_more): appended when the note leaves room.
pub fn note_more(body: impl FnOnce(&mut Row<'_>)) {
    let used = fault_used_c();
    let bytes = fault_bytes_c();
    if used + 1 >= bytes {
        return;
    }
    let mut row = Row::begin_c(fault_c().wrapping_add(used), bytes - used);
    body(&mut row);
}

/// The record's own fields in front of the refusal note (C's join_note_record: "<head>,<note>", the head cut at
/// 127 bytes, the whole at the note's size); false (C's 0).
pub fn note_record(body: impl FnOnce(&mut Row<'_>)) -> bool {
    let bytes = fault_bytes_c();
    let mut inner = [0u8; 256];
    let inner_length = fault_used_c().min(inner.len() - 1);
    inner[..inner_length].copy_from_slice(slice(fault_c().cast_const().cast::<u8>(), inner_length));
    let mut head = [0u8; 128];
    let mut head_row = Row::begin(&mut head);
    body(&mut head_row);
    let head_length = head_row.len().min(head.len() - 1);
    let mut row = Row::begin_c(fault_c(), bytes);
    row.append_chars(&head[..head_length]).append_text(",").append_chars(&inner[..inner_length]);
    false
}

/// WORLD_KEY_CREATED (world_identity.h): an ID record's class of a created object.
pub const KEY_CREATED: u32 = 1;

/// Whether the saved identities table exists (world_identities).
pub fn identities_present() -> bool {
    identities_present_c() != 0
}

/// WORLD_IDENTITY_CAPACITY: the identities table's slots.
pub fn identities_capacity() -> u32 {
    identities_capacity_c()
}

/// Slot `i`'s runtime ID (world_identities[i].runtime; 0 free).
pub fn identity_runtime(i: u32) -> u64 {
    identity_runtime_c(i)
}

/// Slot `i`'s saved key (world_identities[i].saved).
pub fn identity_saved(i: u32) -> u64 {
    identity_saved_c(i)
}

/// Whether the live created table is on (created_enabled() && created_live).
pub fn created_listed() -> bool {
    created_listed_c() != 0
}

/// AcquireSRWLockShared(&created_lock).
pub fn created_lock_shared() {
    created_lock_shared_c();
}

/// ReleaseSRWLockShared(&created_lock).
pub fn created_unlock_shared() {
    created_unlock_shared_c();
}

/// The live created objects (created_live_count).
pub fn created_count() -> u32 {
    created_count_c()
}

/// Created object `i`'s runtime ID.
pub fn created_runtime(i: u32) -> u64 {
    created_runtime_c(i)
}

/// Created object `i`'s portable key (created_live[i].created).
pub fn created_id(i: u32) -> u64 {
    created_id_c(i)
}

/// Whether a census capture saw created object `i` (created_live[i].captured).
pub fn created_captured(i: u32) -> bool {
    created_captured_c(i) != 0
}

/// world_created_generation (an interlocked read).
pub fn created_generation() -> u64 {
    created_generation_c()
}

/// Whether this session keeps a census (world_hash_items).
pub fn census_ready() -> bool {
    census_ready_c() != 0
}

/// The census rows (saved and created).
pub fn census_rows() -> u32 {
    census_rows_c()
}

/// Census row `i`'s saved key and runtime ID.
pub fn census_item(i: u32) -> (u64, u64) {
    (census_saved_c(i), census_runtime_c(i))
}

/// The package's IDS table (join_rx.t.ids; NULL none).
pub fn rx_ids_table() -> Address {
    rx_ids_table_c()
}

/// ID record `i`'s class (join_rx.t.ids[i].klass).
pub fn rx_id_klass(i: u32) -> u32 {
    rx_id_klass_c(i)
}

/// ID record `i`'s pad.
pub fn rx_id_pad(i: u32) -> u32 {
    rx_id_pad_c(i)
}

/// ID record `i`'s portable key.
pub fn rx_id_portable(i: u32) -> u64 {
    rx_id_portable_c(i)
}

/// The package's GONE records (join_rx.t.ngone).
pub fn rx_gone_count() -> u32 {
    rx_ngone_c()
}

/// The first GONE record's portable key's address (&join_rx.t.gone[0].portable).
pub fn rx_gone_first() -> Address {
    rx_gone_first_c()
}

/// join_capture_gone for C: the census map's find by runtime ID (kind 4) as a test (C calls `find` unchecked).
fn capture_gone_c(
    t: *mut JoinTables,
    find: Option<extern "C" fn(*mut c_void, u64, c_uint) -> *mut c_void>,
    map: *mut c_void,
) -> c_int {
    let in_map =
        |runtime: u64| !find.expect("join_capture_gone find")(map, runtime, CENSUS_FIND_RUNTIME).is_null();
    flag(identities_capture::capture_gone(TablesOut(t), !map.is_null(), in_map))
}

/// world_hash's kind of a find by runtime ID (C's 4).
const CENSUS_FIND_RUNTIME: c_uint = 4;

/// join_row_keys for C: *keys set when a package is loaded (C's rows, NULL for none).
fn row_keys_c(keys: *mut *const u64) -> u32 {
    let (rows, count, loaded) = identities_capture::row_keys();
    if loaded {
        put(keys, rows.map_or(core::ptr::null(), |b| b.as_ptr().cast_const()));
    }
    count
}

/// join_gone_keys for C.
fn gone_keys_c(keys: *mut *const u64) -> u32 {
    match identities_capture::gone_keys() {
        Some((first, count)) => {
            put(keys, first.as_c().cast_const().cast::<u64>());
            count
        }
        None => 0,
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

/// C's lockstep_sha256_ctx (core/sha256.h's portable SHA-256), held as bytes whose layout is C's (its size checked
/// at the start).
pub struct PortableSha([u64; 16]);

impl PortableSha {
    /// lockstep_sha256_init over a fresh context.
    pub fn start() -> Self {
        assert!(sha_context_bytes_c() <= core::mem::size_of::<Self>(), "lockstep_sha256_ctx fits");
        let mut context = Self([0; 16]);
        sha_init_c(context.0.as_mut_ptr().cast());
        context
    }

    /// lockstep_sha256_update with `data`.
    pub fn update(&mut self, data: &[u8]) {
        sha_update_c(self.0.as_mut_ptr().cast(), data.as_ptr(), data.len());
    }

    /// lockstep_sha256_final into `out`.
    pub fn finish(&mut self, out: &mut [u8; 32]) {
        sha_final_c(self.0.as_mut_ptr().cast(), out.as_mut_ptr());
    }
}

/// A wide path C hands over, with its 0 (wcslen + 1 units; empty for NULL).
fn wide_path<'a>(path: *const u16) -> &'a [u16] {
    if path.is_null() {
        return &[];
    }
    slice(path, wide_length_c(path) + 1)
}

/// join_wide for C: `utf8` into C's `out` of `cap` units.
fn wide_c(utf8: CText, out: *mut u16, cap: usize) -> c_int {
    flag(files_read::wide(utf8.bytes(), slice_mut(out, cap)))
}

/// join_file_sha for C: the digest into C's 32 bytes at `sha` (NULL ends the process: C's write faults).
fn file_sha_c(path: *const u16, sha: *mut u8, bytes: &mut u64) -> c_int {
    let sha: &mut [u8; 32] = slice_mut(sha, 32).try_into().expect("join_file_sha: 32 bytes");
    flag(files_hash::file_sha(wide_path(path), sha, bytes))
}

/// join_file_read for C: *data cleared first; the block (C frees it) and *size on success.
fn file_read_c(path: *const u16, data: *mut *mut u8, size: *mut usize) -> c_int {
    put(data, core::ptr::null_mut());
    let Some((block, length)) = files_read::file_read(wide_path(path)) else {
        return 0;
    };
    put(data, block.as_ptr());
    put(size, length);
    1
}

/// join_file_write for C: `size` bytes at `data` to `path` (a NULL path ends the process: C's wcslen faults).
fn file_write_c(path: *const u16, data: *const u8, size: usize) -> c_int {
    flag(files_write::file_write(wide_path(path), slice(data, size)))
}

/// gzd_gzip's answer: whether it packed (C's int), the C-heap gzip (C's z.data; C frees it either way) and its size.
pub struct Gzip {
    /// gzd_gzip answered 1.
    pub done: bool,
    /// z.data (None for NULL).
    pub data: Option<CBlock<u8>>,
    /// z.size.
    pub size: usize,
}

/// gzd_gzip of `input` on `threads` threads (session/join/deflate's kept C part).
pub fn gzip(input: &[u8], threads: u32) -> Gzip {
    let mut data: *mut u8 = core::ptr::null_mut();
    let mut size: usize = 0;
    let done = gzip_c(input.as_ptr(), input.len(), threads, &mut data, &mut size);
    Gzip { done: is(done), data: CBlock::from_c(data), size }
}

/// The processors Windows reports (GetSystemInfo's dwNumberOfProcessors; no core API for it yet).
pub fn processors() -> u32 {
    processors_c()
}

/// A C-heap wide block's address, a thread's argument (CreateThread's LPVOID).
pub fn block_address(block: CBlock<u16>) -> Address {
    Address::new(block.as_ptr() as usize)
}

/// join_raw_delete_main's entry: the C-heap copy of the raw save's path its starter handed over.
pub extern "system" fn raw_delete_entry(copy: Address) -> u32 {
    if let Some(block) = CBlock::from_c(copy.value() as *mut u16) {
        raws_delete::delete_run(block);
    }
    0
}

/// join_save_gzip for C: the gzip's digest into C's 32 bytes at `sha` (NULL ends the process: C's write faults).
fn save_gzip_c(raw: *const u16, gz: *const u16, sha: *mut u8, bytes: &mut u64) -> c_int {
    let sha: &mut [u8; 32] = slice_mut(sha, 32).try_into().expect("join_save_gzip: 32 bytes");
    flag(saves_compress::save_gzip(wide_path(raw), wide_path(gz), sha, bytes))
}

/// One kept boot event (C's join_bootev_item): its source, the event and its time.
pub struct KeptItem {
    /// The object the event was posted to.
    pub source: Address,
    /// The event.
    pub event: Address,
    /// Its time.
    pub time: f64,
}

/// How many boot events the hold kept (join_bootev_n; read each pass as C's loop does).
pub fn kept_count() -> u32 {
    kept_count_c()
}

/// Kept boot event `i` (join_bootev_items[i]).
pub fn kept_item(i: u32) -> KeptItem {
    KeptItem { source: kept_source_c(i), event: kept_event_c(i), time: kept_time_c(i) }
}

/// The kept list freed and emptied (join_bootev_items, join_bootev_n, join_bootev_cap).
pub fn kept_clear() {
    kept_clear_c();
}

/// One more kept event posted again (join_bootev_reposted, boot_events.h's count).
pub fn reposted_bump() {
    reposted_bump_c();
}

/// The package's GATE game time at T as its bits (join_rx.t.gate.game).
pub fn rx_game_bits() -> u64 {
    rx_game_c()
}

/// Whether the session's EVQT names `portable` with class `class` due at `now` (join_evqt_session_due).
pub fn session_due(portable: u64, class: u32, now: f64) -> bool {
    is(session_due_c(portable, class, now))
}

/// The NPCs the session's EVQT PAYLOAD records name due at `now` (join_npc_payloads; 0: a saver without them).
pub fn npc_payloads(now: f64) -> u32 {
    npc_payloads_c(now)
}

/// Whether `event` is an NPC created event (join_npc_event_is).
pub fn npc_event_is(event: Address) -> bool {
    is(npc_event_is_c(event))
}

/// Whether the session's EVQT names the NPC of the NPC created `event` due at `now` (join_npc_event_session).
pub fn npc_event_session(event: Address, now: f64) -> bool {
    is(npc_event_session_c(event, now))
}

/// `event` destroyed unheard (join_event_destroy: X4's destructor unless a test set another).
pub fn event_destroy(event: Address) {
    event_destroy_c(event);
}

/// `event` posted to `source` at `time`, not immediate (join_evqt_post: X4's PostEvent unless a test set another).
pub fn event_post(source: Address, event: Address, time: f64) {
    event_post_c(source, event, time);
}

/// The address C's `unsigned char *` names.
fn address_of(pointer: *mut u8) -> Address {
    Address::new(pointer as usize)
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

/// join_ctx_list for C: *out and *count cleared first, the list's block (C frees it) and count on success.
fn ctx_list_c(e: *const JoinEngine, out: *mut *mut usize, count: *mut u32) -> c_int {
    put(out, core::ptr::null_mut());
    put(count, 0);
    let Some((items, n)) = contexts_list::ctx_list(Engine(e)) else {
        return 0;
    };
    put(out, items.map_or(core::ptr::null_mut(), CBlock::as_ptr));
    put(count, n);
    1
}

/// join_vector_index for C: the index, the vector's length into *count.
fn vector_index_c(at: usize, item: usize, dense: c_int, count: &mut u32) -> i64 {
    let (index, length) = keys_cache::vector_index(at, item, dense != 0);
    *count = length;
    index
}

/// join_append for C: only the text bytes C reads (while room is left) are taken as a slice.
fn append_c(out: *mut c_char, capacity: usize, used: usize, text: *const c_char, n: usize) -> usize {
    let room = if used + 1 < capacity { capacity - 1 - used } else { 0 };
    let text = slice(text.cast::<u8>(), n.min(room));
    keys_cache::append(slice_mut(out.cast::<u8>(), capacity), used, text)
}

/// join_static_path for C: `out` NULL (no text: the cache serves) or a buffer of `capacity` bytes.
fn static_path_c(e: *const JoinEngine, s: usize, key: &mut u64, out: *mut c_char, capacity: usize) -> c_int {
    let out = if out.is_null() { None } else { Some(slice_mut(out.cast::<u8>(), capacity)) };
    match cues_name::static_path(Engine(e), s, out) {
        Some(found) => {
            *key = found;
            1
        }
        None => 0,
    }
}

/// join_static_key for C.
fn static_key_c(e: *const JoinEngine, s: usize, key: &mut u64) -> c_int {
    match cues_name::static_key(Engine(e), s) {
        Some(found) => {
            *key = found;
            1
        }
        None => 0,
    }
}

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
        join_statics: [KeyCache; 4096] = STATE.statics;
        join_cuei_seen: u32 = STATE.cuei_seen;
        join_cuei_other: u32 = STATE.cuei_other;
        join_cuei_cap: u32 = STATE.cuei_cap;
        join_cuei_table_test: Address = STATE.cuei_table_test;
        join_cap_site: c_uint = STATE.cap_site;
        join_raw_deletes: Volatile<c_long> = STATE.raw_deletes;
        join_raw_deletes_done: Volatile<c_long> = STATE.raw_deletes_done;
        join_bootev_session_on: c_int = STATE.bootev_session_on;
        join_bootev_session_dropped: u32 = STATE.bootev_session_dropped;
        join_mute_load_npcs_on: c_int = STATE.mute_load_npcs_on;
        join_npc_dropped: u32 = STATE.npc_dropped;
        join_hold_fire_on: c_int = STATE.hold_fire_on;
        join_hold_bullets_on: c_int = STATE.hold_bullets_on;
        join_bootev_released: u32 = STATE.bootev_released;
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
        fn join_ctx_key(e: *const JoinEngine, ctx: usize, k: &mut CtxRecord, flags: &mut c_uint) -> c_int =
            flag(contexts_list::ctx_key(Engine(e), ctx, k, flags));
        fn join_note_ctx(place: CText, index: c_uint, ctx: usize) = contexts_list::note_ctx(place, index, ctx);
        fn join_ctx_list(e: *const JoinEngine, out: *mut *mut usize, count: *mut u32) -> c_int =
            ctx_list_c(e, out, count);
        fn join_keys_reset() = keys_cache::keys_reset();
        fn join_vector_index(at: usize, item: usize, dense: c_int, count: &mut u32) -> i64 =
            vector_index_c(at, item, dense, count);
        fn join_append(out: *mut c_char, cap: usize, used: usize, text: *const c_char, n: usize) -> usize =
            append_c(out, cap, used, text, n);
        fn join_static_path(e: *const JoinEngine, s: usize, key: &mut u64, out: *mut c_char, cap: usize) -> c_int =
            static_path_c(e, s, key, out, cap);
        fn join_static_key(e: *const JoinEngine, s: usize, key: &mut u64) -> c_int = static_key_c(e, s, key);
        fn join_cue_key(e: *const JoinEngine, at: usize, r: &mut MdRecord) -> c_int =
            flag(cues_name::cue_key(Engine(e), at, r));
        fn join_audit(t: *mut JoinTables) -> c_uint = modules_audit::audit(TablesOut(t));
        fn join_capture_cuei(t: *mut JoinTables) -> c_int = flag(cues_ordinal::capture(TablesOut(t)));
        fn join_cuei_runtime(ordinal: u32) -> u64 = cues_ordinal::runtime_of(ordinal);
        fn join_capture_ctx(e: *const JoinEngine, t: *mut JoinTables) -> c_int =
            flag(contexts_capture::capture_ctx(Engine(e), TablesOut(t)));
        fn join_tree_next(node: usize, header: usize) -> usize = contexts_capture::tree_next(node, header);
        fn join_capture_wake(e: *const JoinEngine, t: *mut JoinTables) -> c_int =
            flag(contexts_capture::capture_wake(Engine(e), TablesOut(t)));
        fn join_capture_vec(e: *const JoinEngine, t: *mut JoinTables) -> c_int =
            flag(contexts_capture::capture_vec(Engine(e), TablesOut(t)));
        fn join_capture_md(e: *const JoinEngine, t: *mut JoinTables) -> c_int =
            flag(cues_capture::capture_md(Engine(e), TablesOut(t)));
        fn join_capture_ids(t: *mut JoinTables) -> c_int = flag(identities_capture::capture_ids(TablesOut(t)));
        fn join_capture_gone(
            t: *mut JoinTables,
            find: Option<extern "C" fn(*mut c_void, u64, c_uint) -> *mut c_void>,
            map: *mut c_void,
        ) -> c_int = capture_gone_c(t, find, map);
        fn join_row_keys(keys: *mut *const u64) -> u32 = row_keys_c(keys);
        fn join_gone_keys(keys: *mut *const u64) -> u32 = gone_keys_c(keys);
        fn join_fixture_any(g: *const JoinGate) -> c_int = flag(identities_capture::fixture_any(Gate(g)));
        fn join_wide(utf8: CText, out: *mut u16, cap: usize) -> c_int = wide_c(utf8, out, cap);
        fn join_file_sha(path: *const u16, sha: *mut u8, bytes: &mut u64) -> c_int = file_sha_c(path, sha, bytes);
        fn join_file_read(path: *const u16, data: *mut *mut u8, size: *mut usize) -> c_int =
            file_read_c(path, data, size);
        fn join_file_write(path: *const u16, data: *const u8, size: usize) -> c_int = file_write_c(path, data, size);
        fn join_save_gzip(raw: *const u16, gz: *const u16, sha: *mut u8, bytes: &mut u64) -> c_int =
            save_gzip_c(raw, gz, sha, bytes);
        fn join_bootev_session_keep(source: *mut u8, event: *mut u8, now: f64) -> c_int =
            flag(events_repost::session_keep(address_of(source), address_of(event), now));
        fn join_bootev_first_reference(event: *mut u8) -> *mut u8 =
            events_repost::first_reference(address_of(event)).map_or(core::ptr::null_mut(), |h| h.value() as *mut u8);
        fn join_rcnt_kept_refs(object: *mut u8, now: f64) -> u32 = events_repost::kept_references(address_of(object), now);
        fn join_bootev_repost() = events_repost::repost();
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
        fn engine_ctx_vtable_c(e: *const JoinEngine) -> usize = "e->ctx_vtable";
        fn engine_cue_vtable_c(e: *const JoinEngine) -> usize = "e->cue_vtable";
        fn engine_ctx_head_c(e: *const JoinEngine) -> usize = "e->ctx_head";
        fn engine_ctx_tail_c(e: *const JoinEngine) -> usize = "e->ctx_tail";
        fn fault_c() -> *mut c_char = "join_fault";
        fn fault_bytes_c() -> usize = "sizeof(join_fault)";
        fn join_key_c(runtime: u64, klass: &mut c_uint) -> u64 = "join_key(runtime, klass)";
        fn join_script_c(ctx: usize) -> u64 = "join_script(ctx)";
        fn items_read_c(begin: usize, items: *mut usize, bytes: u32) -> c_int =
            "join_read((const void *)begin, items, bytes)";
        fn cue_path_c(vtable: usize, s: usize, text: *mut c_char, capacity: usize, key: &mut u64) -> c_int =
            "({ cue_path p; const int found = cue_path_with(join_read, vtable, s, text, capacity, &p); if (found) { *key = p.key; } else { char why[sizeof(join_fault)]; cue_path_text(&p, why, sizeof(why)); (void)join_note(\"%s\", why); } found; })";
        fn tables_modules_clear_c(t: *mut JoinTables) =
            "(void)(free(t->modules), t->modules = NULL, t->modules_len = 0, t->nmodules = 0)";
        fn tables_modules_bump_c(t: *mut JoinTables) = "(void)++t->nmodules";
        fn tables_modules_set_c(t: *mut JoinTables, data: *mut c_char, length: usize) =
            "(void)(t->modules = data, t->modules_len = length)";
        fn tables_unsupported_set_c(t: *mut JoinTables, bad: u32) = "(void)(t->gate.unsupported = bad)";
        fn tables_ncuei_c(t: *mut JoinTables) -> u32 = "t->ncuei";
        fn tables_ncuei_set_c(t: *mut JoinTables, count: u32) = "(void)(t->ncuei = count)";
        fn tables_cuei_c(t: *mut JoinTables) -> *mut CueiRecord = "t->cuei";
        fn tables_cuei_grow_c(t: *mut JoinTables, cap: &mut u32) -> c_int =
            "join_grow((void **)&t->cuei, &t->ncuei, cap, sizeof(*t->cuei))";
        fn engine_director_c(e: *const JoinEngine) -> Address = "e->director";
        fn engine_scheduler_c(e: *const JoinEngine) -> Address = "e->scheduler";
        fn engine_md_seq_c(e: *const JoinEngine) -> Address = "(unsigned char *)e->md_seq";
        fn gate_fixture_count_c(g: *const JoinGate) -> u32 = "(uint32_t)(sizeof(g->fixture) / sizeof(g->fixture[0]))";
        fn gate_fixture_c(g: *const JoinGate, a: u32) -> u32 = "g->fixture[a]";
        fn fault_used_c() -> usize = "strlen(join_fault)";
        fn tables_ctx_push_c(t: *mut JoinTables, cap: &mut u32, r: &CtxRecord) -> c_int =
            "JOIN_PUSH(t->ctx, t->nctx, *cap, *r)";
        fn tables_nctx_c(t: *mut JoinTables) -> u32 = "t->nctx";
        fn tables_ctx_c(t: *mut JoinTables) -> *mut CtxRecord = "t->ctx";
        fn tables_gate_ctx_set_c(t: *mut JoinTables, count: u32, ambiguous: u32) =
            "(void)(t->gate.ctx_count = count, t->gate.ambiguous = ambiguous)";
        fn tables_wake_push_c(t: *mut JoinTables, cap: &mut u32, r: &WakeRecord) -> c_int =
            "JOIN_PUSH(t->wake, t->nwake, *cap, *r)";
        fn tables_nwake_c(t: *mut JoinTables) -> u32 = "t->nwake";
        fn tables_gate_wake_set_c(t: *mut JoinTables, count: u32) = "(void)(t->gate.wake_count = count)";
        fn tables_gate_vec_index_set_c(t: *mut JoinTables, index: u32) = "(void)(t->gate.vec_index = index)";
        fn tables_vec_push_c(t: *mut JoinTables, cap: &mut u32, r: &VecRecord) -> c_int =
            "JOIN_PUSH(t->vec, t->nvec, *cap, *r)";
        fn tables_gate_vec_set_c(t: *mut JoinTables, v: u32, count: u32) =
            "(void)(v ? (t->gate.vec1 = count) : (t->gate.vec0 = count))";
        fn tables_md_push_c(t: *mut JoinTables, cap: &mut u32, r: &MdRecord) -> c_int =
            "JOIN_PUSH(t->md, t->nmd, *cap, *r)";
        fn tables_nmd_c(t: *mut JoinTables) -> u32 = "t->nmd";
        fn tables_gate_md_seq_set_c(t: *mut JoinTables, sequence: u32) = "(void)(t->gate.md_seq = sequence)";
        fn tables_gate_md_void_bump_c(t: *mut JoinTables) = "(void)++t->gate.md_void";
        fn tables_gate_md_count_set_c(t: *mut JoinTables, count: u32) = "(void)(t->gate.md_count = count)";
        fn tables_gate_md_lists_set_c(t: *mut JoinTables, release: u32, queued: u32) =
            "(void)(t->gate.md_release = release, t->gate.md_queued = queued)";
        fn tables_ids_push_c(t: *mut JoinTables, cap: &mut u32, r: &IdRecord) -> c_int =
            "JOIN_PUSH(t->ids, t->nids, *cap, *r)";
        fn tables_nids_out_c(t: *mut JoinTables) -> u32 = "t->nids";
        fn tables_ids_c(t: *mut JoinTables) -> *mut IdRecord = "t->ids";
        fn tables_gate_created_live_set_c(t: *mut JoinTables, count: u32) = "(void)(t->gate.created_live = count)";
        fn tables_gate_identities_set_c(t: *mut JoinTables, count: u32, generation: u64) =
            "(void)(t->gate.identities = count, t->gate.created_generation = generation)";
        fn tables_gone_push_c(t: *mut JoinTables, cap: &mut u32, r: &GoneRecord) -> c_int =
            "JOIN_PUSH(t->gone, t->ngone, *cap, *r)";
        fn tables_ngone_c(t: *mut JoinTables) -> u32 = "t->ngone";
        fn tables_gone_c(t: *mut JoinTables) -> *mut GoneRecord = "t->gone";
        fn identities_present_c() -> c_int = "world_identities != NULL";
        fn identities_capacity_c() -> u32 = "WORLD_IDENTITY_CAPACITY";
        fn identity_runtime_c(i: u32) -> u64 = "world_identities[i].runtime";
        fn identity_saved_c(i: u32) -> u64 = "world_identities[i].saved";
        fn created_listed_c() -> c_int = "created_enabled() && created_live";
        fn created_lock_shared_c() = "AcquireSRWLockShared(&created_lock)";
        fn created_unlock_shared_c() = "ReleaseSRWLockShared(&created_lock)";
        fn created_count_c() -> u32 = "created_live_count";
        fn created_runtime_c(i: u32) -> u64 = "created_live[i].runtime";
        fn created_id_c(i: u32) -> u64 = "created_live[i].created";
        fn created_captured_c(i: u32) -> c_int = "created_live[i].captured != 0";
        fn created_generation_c() -> u64 = "(uint64_t)InterlockedCompareExchange64(&world_created_generation, 0, 0)";
        fn census_ready_c() -> c_int = "world_hash_items != NULL";
        fn census_rows_c() -> u32 = "world_hash_count + world_hash_created_count";
        fn census_saved_c(i: u32) -> u64 = "world_hash_item_at(i)->saved";
        fn census_runtime_c(i: u32) -> u64 = "world_hash_item_at(i)->runtime";
        fn rx_ids_table_c() -> Address = "(unsigned char *)join_rx.t.ids";
        fn rx_id_klass_c(i: u32) -> u32 = "join_rx.t.ids[i].klass";
        fn rx_id_pad_c(i: u32) -> u32 = "join_rx.t.ids[i].pad";
        fn rx_id_portable_c(i: u32) -> u64 = "join_rx.t.ids[i].portable";
        fn rx_ngone_c() -> u32 = "join_rx.t.ngone";
        fn rx_gone_first_c() -> Address = "(unsigned char *)&join_rx.t.gone[0].portable";
        fn rid_set_c() -> c_int = "rid_mode == RID_SET";
        fn evq_next_c(node: Address) -> Address = "join_evq_next(node)";
        fn rx_ncuei_c() -> u32 = "join_rx.t.ncuei";
        fn rx_cuei_ordinal_c(i: u32) -> u32 = "join_rx.t.cuei[i].ordinal";
        fn rx_cuei_runtime_c(i: u32) -> u64 = "join_rx.t.cuei[i].runtime";
        fn armed_world_identities_c() -> c_int = "world_identity_installed != 0";
        fn armed_created_identities_c() -> c_int = "created_armed != 0";
        fn armed_portable_created_c() -> c_int = "world_portable_created != 0";
        fn armed_runtime_ids_c() -> c_int = "rid_mode != 0";
        fn armed_ai_wait_rng_c() -> c_int = "ai_wait_armed != 0";
        fn armed_md_resume_rng_c() -> c_int = "md_resume_armed != 0";
        fn armed_ai_schedule_c() -> c_int = "ai_sched_armed != 0";
        fn armed_boot_hold_c() -> c_int = "boot_hold_armed != 0";
        fn armed_md_timed_rng_c() -> c_int = "md_timed_armed != 0";
        fn armed_script_rng_c() -> c_int = "script_rng_armed != 0";
        fn armed_find_order_c() -> c_int = "find_order_armed != 0";
        fn armed_region_rng_c() -> c_int = "region_rng_armed != 0";
        fn armed_spawn_rng_c() -> c_int = "spawn_rng_armed != 0";
        fn armed_gravidar_deadlines_c() -> c_int = "gdl_armed != 0";
        fn armed_speech_time_c() -> c_int = "speech_time_armed != 0";
        fn armed_event_order_c() -> c_int = "event_order_armed != 0";
        fn armed_event_rng_c() -> c_int = "event_rng_armed != 0";
        fn armed_attention_c() -> c_int = "attention_installed != 0";
        fn armed_nav_c() -> c_int = "nav_installed != 0";
        fn armed_nav_cadence_c() -> c_int = "nav_cadence_installed != 0";
        fn armed_nav_player_c() -> c_int = "nav_player_installed != 0";
        fn armed_nav_octree_c() -> c_int = "noct_installed != 0";
        fn armed_nav_mesh_c() -> c_int = "nmesh_installed != 0";
        fn armed_mass_traffic_c() -> c_int = "mt_installed != 0";
        fn armed_character_play_c() -> c_int = "cplay_installed != 0";
        fn armed_region_camera_c() -> c_int = "rc_installed != 0";
        fn armed_view_points_c() -> c_int = "view_installed != 0";
        fn armed_hybrid_c() -> c_int = "hyb_armed != 0";
        fn armed_travel_c() -> c_int = "travel_installed != 0";
        fn armed_path_parallel_c() -> c_int = "ppar_installed != 0";
        fn armed_travel_snapshot_c() -> c_int = "tsnap_installed != 0";
        fn armed_path_determinism_c() -> c_int = "path_det_mask != 0";
        fn armed_pilot_c() -> c_int = "pilot_armed != 0";
        fn armed_command_order_c() -> c_int = "co_armed != 0";
        fn armed_bullet_cadence_c() -> c_int = "bullet_cadence_installed != 0";
        fn armed_speak_timer_c() -> c_int = "speak_timer_installed != 0";
        fn armed_render_rng_c() -> c_int = "render_rng_installed != 0";
        fn armed_weapon_fire_c() -> c_int = "wfire_installed != 0";
        fn armed_engine_rng_c() -> c_int = "erng_installed != 0";
        fn armed_build_rng_c() -> c_int = "brng_installed != 0";
        fn armed_ship_sound_c() -> c_int = "ss_installed != 0";
        fn armed_player_timer_c() -> c_int = "pt_installed != 0";
        fn armed_hazard_check_c() -> c_int = "hzc_installed != 0";
        fn armed_warp_rng_c() -> c_int = "wr_installed != 0";
        fn armed_tempzone_order_c() -> c_int = "tz_installed != 0";
        fn armed_gravidar_wide_c() -> c_int = "gwide_active != 0";
        fn armed_supply_rows_c() -> c_int = "spr_installed != 0";
        fn armed_ui_lazy_c() -> c_int = "ul_installed != 0";
        fn armed_portable_math_c() -> c_int = "pmath_installed != 0";
        fn armed_exact_reciprocal_c() -> c_int = "xrcp_installed != 0";
        fn armed_fp_env_c() -> c_int = "fpenv_installed != 0";
        fn armed_decimal_c() -> c_int = "pdec_installed != 0";
        fn armed_path_budget_c() -> c_int = "pbud_installed != 0";
        fn armed_path_transforms_c() -> c_int = "ptf_installed != 0";
        fn armed_body_pose_c() -> c_int = "bpose_installed != 0";
        fn armed_supply_wants_c() -> c_int = "sw_installed != 0";
        fn armed_loadout_order_c() -> c_int = "ll_installed != 0";
        fn armed_order_canon_c() -> c_int = "oc_installed != 0";
        fn armed_pick_order_c() -> c_int = "po_installed != 0";
        fn armed_macro_arena_c() -> c_int = "ma_installed != 0";
        fn armed_economy_load_c() -> c_int = "eco_installed != 0";
        fn armed_fp_redirect_c() -> c_int = "fr_installed != 0";
        fn armed_physics_trace_c() -> c_int = "ptrace_installed != 0";
        fn armed_shape_order_c() -> c_int = "sorder_installed != 0";
        fn armed_radar_c() -> c_int = "radar_installed != 0";
        fn armed_gravidar_c() -> c_int = "gravidar_installed != 0";
        fn armed_interrupt_c() -> c_int = "interrupt_installed || interrupt_event_installed";
        fn armed_damage_c() -> c_int = "damage_installed != 0";
        fn armed_contact_c() -> c_int = "contact_installed != 0";
        fn armed_ai_c() -> c_int = "ai_seeded != 0";
        fn armed_agent_c() -> c_int = "agent_seeded != 0";
        fn armed_ship_c() -> c_int = "ship_seeded != 0";
        fn armed_weapon_c() -> c_int = "weapon_seeded != 0";
        fn armed_params_c() -> c_int = "params_installed != 0";
        fn armed_velocity_c() -> c_int = "velocity_installed != 0";
        fn armed_shape_c() -> c_int = "shape_installed != 0";
        fn armed_bullet_c() -> c_int = "bullet_installed != 0";
        fn armed_death_c() -> c_int = "death_installed != 0";
        fn armed_mass_c() -> c_int = "mass_installed != 0";
        fn armed_flight_c() -> c_int = "flight_installed != 0";
        fn armed_spline_c() -> c_int = "spline_installed != 0";
        fn wide_length_c(path: *const u16) -> usize = "wcslen(path)";
        fn sha_context_bytes_c() -> usize = "sizeof(lockstep_sha256_ctx)";
        fn sha_init_c(c: *mut c_void) = "lockstep_sha256_init((lockstep_sha256_ctx *)c)";
        fn sha_update_c(c: *mut c_void, data: *const u8, length: usize) =
            "lockstep_sha256_update((lockstep_sha256_ctx *)c, data, length)";
        fn sha_final_c(c: *mut c_void, out: *mut u8) = "lockstep_sha256_final((lockstep_sha256_ctx *)c, out)";
        fn gzip_c(input: *const u8, n: usize, threads: u32, data: *mut *mut u8, size: *mut usize) -> c_int =
            "({ gzd_out z; const int done = gzd_gzip(input, n, threads, &z); *data = z.data; *size = z.size; done; })";
        fn processors_c() -> u32 = "({ SYSTEM_INFO si; GetSystemInfo(&si); (uint32_t)si.dwNumberOfProcessors; })";
        fn kept_count_c() -> u32 = "join_bootev_n";
        fn kept_source_c(i: u32) -> Address = "join_bootev_items[i].source";
        fn kept_event_c(i: u32) -> Address = "join_bootev_items[i].event";
        fn kept_time_c(i: u32) -> f64 = "join_bootev_items[i].time";
        fn kept_clear_c() =
            "(void)(free(join_bootev_items), join_bootev_items = NULL, join_bootev_n = join_bootev_cap = 0)";
        fn reposted_bump_c() = "(void)++join_bootev_reposted";
        fn rx_game_c() -> u64 = "join_rx.t.gate.game";
        fn session_due_c(portable: u64, class: u32, now: f64) -> c_int = "join_evqt_session_due(portable, class, now)";
        fn npc_payloads_c(now: f64) -> u32 = "join_npc_payloads(now)";
        fn npc_event_is_c(event: Address) -> c_int = "join_npc_event_is(event)";
        fn npc_event_session_c(event: Address, now: f64) -> c_int = "join_npc_event_session(event, now)";
        fn event_destroy_c(event: Address) = "join_event_destroy(event)";
        fn event_post_c(source: Address, event: Address, time: f64) = "join_evqt_post(source, event, time, 0)";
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
        WORLD_KEY_NONE = KEY_NONE;
        JOIN_MAX_RECORDS = MAX_RECORDS;
        JOIN_ROOTS = ROOTS;
        JOIN_CUE_DEPTH = cues_name::CUE_DEPTH;
        JOIN_CUE_CREATORS = cues_name::CUE_CREATORS;
        JOIN_CUE_LIST_MAX = keys_cache::LIST_MAX;
        JOIN_CTX_PREV = ai_script_context::LIST_PREV;
        JOIN_CTX_NEXT = ai_script_context::LIST_NEXT;
        JOIN_CTX_SCRIPT = ai_script_context::SCRIPT;
        JOIN_CTX_ENTITY = ai_script_context::ENTITY;
        JOIN_CUE_PARENT = cue::PARENT;
        JOIN_CUE_DEF = cue::DEFINITION;
        JOIN_CUE_CREATOR = cue::CREATOR;
        JOIN_CUE_ROOT = cue::ROOT;
        JOIN_CUE_STATE = cue::STATE;
        JOIN_CUE_CHILDREN = cue::SUB_CUES;
        JOIN_CUE_INSTANCES = cue::CREATED_INSTANCES;
        JOIN_CUE_ACTIVATION = cue::ACTIVATION;
        JOIN_CUE_VTABLE = cue::global::VTABLE.rva;
        JOIN_CUEI_TABLE = script_value_table::global::INSTANCE.rva;
        JOIN_CUEI_TYPE = script_value_table::proposed::TYPE_CUE;
        JOIN_CUEI_POINTER = cue::SCRIPT_REF_BASE;
        WORLD_KEY_CREATED = KEY_CREATED;
        JOIN_DIR_TREE = ai_director::proposed::WAKE_TREE;
        JOIN_TREE_FIRST = ai_wake_tree::proposed::LEFTMOST.offset;
        JOIN_TREE_SIZE = ai_wake_tree::proposed::SIZE;
        JOIN_NODE_KEY = ai_wake_tree::proposed::NODE_KEY;
        JOIN_NODE_CTX = ai_wake_tree::proposed::NODE_CONTEXT.offset;
        JOIN_DIR_VEC = ai_director::WAKE_VECTORS;
        JOIN_DIR_VEC_INDEX = ai_director::WAKE_VECTOR_INDEX;
        JOIN_CTX_MASK = ai_script_context::WAKE_MASK;
        JOIN_CTX_REASON = ai_script_context::WAKE_REASON;
        JOIN_CTX_DUE = ai_script_context::WAKE_TIME;
        JOIN_CTX_NODE = ai_script_context::WAKE_NODE;
        JOIN_MD_HEAP = md_scheduler::HEAP;
        JOIN_MD_RELEASE = md_scheduler::RELEASE_LIST;
        JOIN_MD_QUEUED = md_scheduler::proposed::QUEUED_LIST;
        JOIN_EVENT_CONTEXT = event::CONTEXT;
    }
    layouts {
        type join_ctx_rec = CtxRecord { owner: owner, script: script, klass: klass, version: version };
        type join_md_rec = MdRecord { name: name, root: root, time: time, activation: activation, seq: seq, kind: kind,
                                      ordinal: ordinal, state: state };
        type join_key_cache = KeyCache { at: at, key: key };
        type join_cuei_rec = CueiRecord { runtime: runtime, ordinal: ordinal, reserved: reserved };
        type join_wake_rec = WakeRecord { owner: owner, script: script, due: due, klass: klass, version: version,
                                          reason: reason, flags: flags };
        type join_vec_rec = VecRecord { owner: owner, script: script, klass: klass, version: version, vector: vector,
                                        position: position, mask: mask, pad: pad };
        type join_id_rec = IdRecord { runtime: runtime, portable: portable, klass: klass, pad: pad };
        type join_gone_rec = GoneRecord { portable: portable };
    }
    opaque {
        type join_tables = JoinTables;
        type join_engine = JoinEngine;
        type join_gate_rec = JoinGate;
    }
}
