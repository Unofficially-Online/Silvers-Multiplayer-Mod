//! What the C unit sees of the world census while C code still reads it (tools/dev/rust_shell.py), and the
//! kept C part's tables, SHA-256 streams, record files and WORLD_STATIC rows (session/world_hash/c_kept.h),
//! the neighbours and the census reader, all by their C names.
use x4::c::*;
use x4::data::{dock_movement_controller, universe, universe_id_map, zone};
use x4::{Address, CText};

use super::super::world_nav::{MOTION_BYTES, RAW_BYTES, Snapshot, TIMING_BYTES as NAV_TIMING_BYTES};
use super::state::STATE;
use super::types::{
    BankPhase, CLASS_CACHE, CREATED_MAX, ClassCache, DATA_BYTES, DOMAINS, Data, Item, PAGE_ROWS,
    RECORD_KEEP_MAX, TIMING_BYTES, VIEW_DEPTH, WATCH_MAX, Watch,
};
use super::{
    banks_read, buffers_write, captures_compute, classes_read, lua_export, motion_read, objects_find,
    objects_read, rows_write, watches_set,
};

/// An object find of X4's shape (C: world_hash_find_fn): (map, runtime ID, mode) -> the object or NULL.
pub type FindFn = Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void>;
/// A per-item observer of a capture (C: world_hash_member_note / world_hash_after_item).
pub type ItemNote = Option<extern "C" fn(u64, *const Item, *mut u8)>;
/// X4's find as a C function.
type FindCall = extern "C" fn(*mut void, u64, c_uint) -> *mut void;

/// The dead zone's type (a temp zone's vtable) as C names it.
const DEAD_ZONE_TYPE: u32 = zone::global::VTABLE.rva;
/// g_Universe as C names it.
const UNIVERSE_RVA: u32 = universe::global::INSTANCE.rva;
/// The universe's camera anchor field as C names it.
const CAMERA_ANCHOR: usize = universe::proposed::CAMERA_ANCHOR;
/// The dock controller's vtable as the dock module names it.
const DOCK_VTABLE: u32 = dock_movement_controller::global::VTABLE.rva;

// ---- what the module calls ----

/// The census reader (C: world_hash_reader; the guarded copy unless a test set another).
pub fn reader() -> Reader {
    Reader(reader_c())
}

/// Call `find` (a test's or X4's) for `id`; NULL for no find.
pub fn find_call(find: FindFn, map: Address, id: u64, mode: u32) -> Address {
    match find {
        Some(find) => Address::new(find(map.as_c().cast(), id, mode) as usize),
        None => Address::NULL,
    }
}

/// X4's own object find (universe_id_map::Find).
pub fn x4_find() -> FindFn {
    Some(universe_id_map::function::FIND.as_c_fn::<FindCall>())
}

/// A stock slot's controller vtable as the one it stands for (players/slots: pslot_canonical_vtable).
pub fn canonical_vtable(vtable: usize) -> usize {
    canonical_vtable_c(vtable)
}

/// The portable key of a runtime ID, 0 without one (world_identity_portable).
pub fn portable_key(runtime: u64) -> u64 {
    portable_c(runtime)
}

/// world_nav's held-still snapshot of `controller` through the census reader; the census stage names the failed
/// check.
pub fn nav_capture(object: Address, controller: Address, runtime: u64, snapshot: &mut Snapshot) -> bool {
    is(nav_capture_c(object.value(), controller.value(), runtime, (snapshot as *mut Snapshot).cast()))
}

/// world_nav's encoding of a snapshot into the timing and motion preimages and the raw bytes.
pub fn nav_encode(
    snapshot: &Snapshot,
    timing: &mut [u8; NAV_TIMING_BYTES],
    motion: &mut [u8; MOTION_BYTES],
    raw: &mut [u8; RAW_BYTES],
    flags: &mut u32,
) {
    nav_encode_c(
        (snapshot as *const Snapshot).cast(),
        timing.as_mut_ptr(),
        motion.as_mut_ptr(),
        raw.as_mut_ptr(),
        flags as *mut u32,
    );
}

/// The dock controllers' state text into `out` (determinism/flight/dock.h).
pub fn dock_state(controller: Address, object: Address, out: &mut [u8; 512]) -> bool {
    is(dock_state_c(controller.value(), object.value(), out.as_mut_ptr().cast()))
}

/// The shield's stored fields as the capture reads them (canonical clock when on).
pub fn shield_state_at(object: Address, out: &mut [u8; 192]) -> bool {
    is(shield_at_c(object.value(), out.as_mut_ptr().cast()))
}

/// The shield's stored fields now (the WORLD_HEALTH row).
pub fn shield_state_now(object: Address, out: &mut [u8; 192]) -> bool {
    is(shield_now_c(object.value(), out.as_mut_ptr().cast()))
}

/// Shields in canonical form (native_gate_world_hash_shields).
pub fn shield_canonical() -> bool {
    is(shield_canonical_c())
}

/// The canonical shield clock of this tick.
pub fn shield_time_set(now: f64) {
    shield_time_set_c(now);
}

/// WORLD_STATIC rows are written at this capture.
pub fn static_now() -> bool {
    is(static_now_c())
}

/// Mark this capture as one with WORLD_STATIC rows.
pub fn static_now_set() {
    static_now_set_c();
}

/// A new capture's WORLD_STATIC state: off, empty, at `tick`.
pub fn static_reset(tick: u64) {
    static_reset_c(tick);
}

/// WORLD_STATIC ticks listed.
pub fn static_tick_count() -> u32 {
    static_tick_count_c()
}

/// WORLD_STATIC tick `i`.
pub fn static_tick_at(i: u32) -> u64 {
    static_tick_at_c(i)
}

/// Whether `kind` is a space a destination is composed through.
pub fn static_space(kind: u32) -> bool {
    is(static_space_c(kind))
}

/// One WORLD_STATIC row of `item`.
pub fn static_row(item: &Item, object: Address) {
    static_row_c((item as *const Item).cast(), object.value());
}

/// List a WORLD_STATIC tick.
pub fn static_add(tick: u64) -> bool {
    is(static_add_c(tick))
}

/// WORLD_STATIC rows go to the crash note.
pub fn static_sink_set() {
    static_sink_set_c();
}

/// The open capture finds through world_hash_find_live.
pub fn find_live_select() {
    find_live_select_c();
}

/// Wait for an unfinished record file.
pub fn record_join() {
    record_join_c();
}

/// Drop an open capture's roots.
pub fn capture_discard() {
    discard_c();
}

/// Hash rows [next, end) at `tick` into the roots.
pub fn capture_run(tick: u64, end: u32) -> bool {
    is(run_c(tick, end))
}

/// Finish the roots and publish the capture at `tick`.
pub fn capture_close(tick: u64) -> bool {
    is(close_c(tick))
}

/// The created rows taken up through the open capture's find.
pub fn created_capture_rows(map: Address) -> bool {
    is(created_rows_c(map.value()))
}

/// The created rows' table exists.
pub fn created_ready() -> bool {
    is(created_ready_c())
}

/// The saved rows' table exists.
pub fn items_ready() -> bool {
    is(items_ready_c())
}

/// Build the table, the created rows and the SHA-256 streams.
pub fn hash_init() -> bool {
    is(hash_init_c())
}

/// Open the navigation index a schema-2 capture builds.
pub fn nav_build_open(total: u32) {
    nav_build_open_c(total);
}

/// The navigation code pins.
pub fn nav_layout_pins() -> bool {
    is(nav_layout_pins_c())
}

/// The nav-only hash over the index through `find`.
pub fn nav_hash_core(find: FindFn, map: Address) -> Option<[u8; 32]> {
    let mut out = [0u8; 32];
    is(nav_hash_core_c(find, map.value(), out.as_mut_ptr())).then_some(out)
}

/// Rows in the navigation index.
pub fn nav_index_count() -> u32 {
    nav_index_count_c()
}

/// The nav-only hash's stage.
pub fn nav_stage() -> CText {
    nav_stage_c()
}

/// Set the nav-only hash's stage.
pub fn nav_stage_set(text: &'static core::ffi::CStr) {
    nav_stage_set_c(CText::of(text));
}

/// The nav-only hash's counters: hashes, gone, moved, last and longest time.
pub fn nav_status_values() -> (u64, u64, u64, u64, u64) {
    (nav_hashes_c(), nav_gone_c(), nav_moved_c(), nav_last_us_c(), nav_max_us_c())
}

/// A nav-only hash's time, the longest and the count.
pub fn nav_time_note(us: u64) {
    nav_time_note_c(us);
}

/// The Lua call comes on the UI thread.
pub fn accept_ui() -> bool {
    is(accept_ui_c())
}

/// The session runs, booted, with portable identities installed.
pub fn boot_ready() -> bool {
    is(boot_ready_c())
}

/// The step's issued tick.
pub fn issued_tick() -> u64 {
    issued_c()
}

/// The UI thread's ID.
pub fn ui_thread() -> u32 {
    ui_thread_c()
}

/// The last capture's summary text.
pub fn summary_text() -> &'static [u8] {
    summary_c().bytes().expect("world_hash_summary")
}

/// Arm the record files with the Lua string `prefix` (NUL-terminated by Lua).
pub fn record_arm(prefix: &[u8], keep: u32) -> bool {
    is(record_arm_c(CText::from_c(prefix.as_ptr().cast()), keep))
}

/// Hand the capture published at `tick` to the record writer.
pub fn record_write(tick: u64) -> bool {
    is(record_write_c(tick))
}

/// The record files' status row into `out`.
pub fn record_status(out: &mut [u8]) -> i32 {
    record_status_c(out.as_mut_ptr().cast(), out.len())
}

/// The record files' stage.
pub fn record_stage() -> &'static [u8] {
    record_stage_c().bytes().expect("world_record_stage")
}

/// Row `index` of the table (saved rows, then created rows).
pub fn item_at(index: u32) -> &'static Item {
    refer(item_at_c(index).cast::<Item>()).expect("world_hash_item_at")
}

/// The table index of changed row `i`.
pub fn changed_at(i: u32) -> u32 {
    changed_at_c(i)
}

/// status_row's answer for a row named `name` of length `n` in `out`.
pub fn status_done(name: &'static core::ffi::CStr, out: &mut [u8], n: i32) -> i32 {
    status_done_c(CText::of(name), out.as_mut_ptr().cast(), out.len(), n)
}

// ---- what C calls ----

/// A record C passes (NULL ends the process as C's fault would).
fn record_mut<'a, T>(pointer: *mut T, name: &str) -> &'a mut T {
    slice_mut(pointer, 1).first_mut().expect(name)
}

/// The caller's four domain buffers.
fn domains<'a>(data: *mut Data) -> &'a mut [Data; DOMAINS] {
    slice_mut(data, DOMAINS).try_into().expect("data")
}

/// world_hash_add: the bytes are read only when they fit.
fn add_c(buffer: *mut Data, data: *const void, length: c_uint) -> c_int {
    let buffer = record_mut(buffer, "buffer");
    if length as usize > DATA_BYTES - buffer.length as usize {
        return 0;
    }
    flag(buffers_write::add(buffer, refer_slice(data.cast::<u8>(), length as usize)))
}

/// world_hash_motion: `flags` may be the item's own flags (the row's call passes &item->flags).
fn motion_c(
    object: *mut void,
    controller: *mut u8,
    motion: *mut Data,
    timing: *mut Data,
    flags: *mut c_uint,
    item: *mut Item,
) -> c_int {
    let object = Address::new(object as usize);
    let controller = Address::new(controller as usize);
    let motion = record_mut(motion, "motion");
    let timing = record_mut(timing, "timing");
    let flags_in_item =
        !item.is_null() && flags as usize == item as usize + core::mem::offset_of!(Item, flags);
    if flags_in_item {
        let item = record_mut(item, "item");
        let mut value = item.flags;
        let ok = motion_read::motion(object, controller, motion, timing, &mut value, Some(&mut *item));
        item.flags = value;
        return flag(ok);
    }
    let item = if item.is_null() { None } else { Some(record_mut(item, "item")) };
    flag(motion_read::motion(object, controller, motion, timing, record_mut(flags, "flags"), item))
}

/// world_hash_watch_add: the text is read only when it has the key's 16 characters.
fn watch_add_c(text: *const c_char, length: usize) -> c_int {
    let text = if text.is_null() {
        None
    } else {
        Some(refer_slice(text.cast::<u8>(), if length == 16 { 16 } else { 0 }))
    };
    flag(watches_set::add(text, length))
}

/// world_spread_step with C's out flag.
#[allow(clippy::too_many_arguments)]
fn spread_step_c(
    tick: u64,
    first: u64,
    publish: u64,
    finish: c_int,
    schema: c_uint,
    find: FindFn,
    published: *mut c_int,
) -> c_int {
    let out = record_mut(published, "published");
    *out = 0;
    let mut done = false;
    let ok = captures_compute::spread_step(tick, first, publish, finish != 0, schema, find, &mut done);
    *out = c_int::from(done);
    flag(ok)
}

/// world_nav_hash: the text when it fits.
fn nav_hash_c(tick: u64, out: *mut c_char, capacity: usize) -> c_int {
    match rows_write::nav_hash(tick) {
        Some(raw) => {
            let n = row_length(out, capacity, |row| rows_write::nav_text(row, tick, &raw));
            flag(n > 0 && (n as usize) < capacity)
        }
        None => 0,
    }
}

/// world_nav_status: the row's length when it fits, else 0.
fn nav_status_c(out: *mut c_char, capacity: usize) -> c_int {
    let n = row_length(out, capacity, rows_write::nav_status);
    if n > 0 && (n as usize) < capacity { n } else { 0 }
}

x4::c_api! {
    module "session/world_hash" prefix x4whash;
    state {
        world_hash_watches: [Watch; 64] = STATE.watches;
        world_hash_watch_count: c_uint = STATE.watch_count;
        world_hash_count: c_uint = STATE.census.count;
        world_hash_created_count: c_uint = STATE.census.created_count;
        world_hash_changes: c_uint = STATE.census.changes;
        world_hash_alive: c_uint = STATE.census.alive;
        world_hash_class_unknown: c_uint = STATE.census.class_unknown;
        world_hash_motion_unknown: c_uint = STATE.census.motion_unknown;
        world_hash_parent_unknown: c_uint = STATE.census.parent_unknown;
        world_hash_tick: u64 = STATE.census.tick;
        world_hash_scans: u64 = STATE.census.scans;
        world_hash_failures: u64 = STATE.census.failures;
        world_hash_failure_id: u64 = STATE.census.failure_id;
        world_hash_schema: c_uint = STATE.census.schema;
        world_hash_stage: *const c_char = STATE.census.stage;
        world_hash_dead_zones: u64 = STATE.census.dead_zones;
        world_hash_dead_skipped: u64 = STATE.census.dead_skipped;
        world_classes: [ClassCache; 512] = STATE.classes.cache;
        world_class_count: c_uint = STATE.classes.count;
        world_hash_member_note: Option<extern "C" fn(u64, *const Item, *mut u8)> = STATE.hooks.member_note;
        world_hash_after_item: Option<extern "C" fn(u64, *const Item, *mut u8)> = STATE.hooks.after_item;
        world_hash_find_raw: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void> = STATE.hooks.find_raw;
        world_health_find: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void> = STATE.hooks.health_find;
        world_capture_find: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void> = STATE.capture.find;
        world_capture_total: c_uint = STATE.capture.total;
        world_capture_next: c_uint = STATE.capture.next;
        world_capture_watch: c_uint = STATE.capture.watch;
        world_capture_last: u64 = STATE.capture.last_tick;
        world_capture_is_open: c_int = STATE.capture.is_open;
        world_view_anchor: *mut u8 = STATE.capture.view_anchor;
        world_view_left: u64 = STATE.capture.view_left;
        world_banks_before: BankPhase = STATE.capture.banks_before;
        world_banks_after: BankPhase = STATE.capture.banks_after;
        world_spread_cancels: u64 = STATE.spread.cancels;
        world_spread_first: u64 = STATE.spread.first;
        world_spread_publish: u64 = STATE.spread.publish;
        world_spread_cycles: u64 = STATE.spread.cycles;
        world_spread_early: u64 = STATE.spread.early;
        world_spread_parts: u64 = STATE.spread.parts;
        world_spread_part_us: u64 = STATE.spread.part_us;
        world_spread_part_max_us: u64 = STATE.spread.part_max_us;
        world_spread_cycle_max_us: u64 = STATE.spread.cycle_max_us;
        world_spread_sum_us: u64 = STATE.spread.sum_us;
        world_spread_cycle_us: u64 = STATE.spread.cycle_us;
    }
    functions {
        fn world_banks_read(phase: *mut BankPhase) -> c_int = flag(banks_read::read(record_mut(phase, "phase")));
        fn world_hash_watch_add(text: *const c_char, length: usize) -> c_int = watch_add_c(text, length);
        fn world_hash_add(b: *mut Data, data: *const void, length: c_uint) -> c_int = add_c(b, data, length);
        fn world_hash_read(b: *mut Data, source: *const void, length: c_uint) -> c_int =
            flag(buffers_write::read(record_mut(b, "buffer"), reader(), Address::new(source as usize), length as usize));
        fn world_class_words(vtable: usize, words: *mut u32) -> c_int =
            flag(classes_read::words(vtable, slice_mut(words, 8).try_into().expect("words")));
        fn world_class_has(words: *const u32, klass: c_uint) -> c_int =
            flag(classes_read::has(refer_slice(words, 8).try_into().expect("words"), klass));
        fn world_class_flags(vtable: usize) -> c_uint = classes_read::flags(vtable);
        fn world_hash_reference(runtime: u64, flags: *mut c_uint) -> u64 =
            motion_read::reference(runtime, record_mut(flags, "flags"));
        fn world_hash_vectors(b: *mut Data, source: *const void, vectors: c_uint) -> c_int =
            flag(motion_read::vectors(record_mut(b, "buffer"), Address::new(source as usize), vectors));
        fn world_hash_motion(object: *mut void, controller: *mut u8, motion: *mut Data,
                             timing: *mut Data, flags: *mut c_uint, item: *mut Item) -> c_int =
            motion_c(object, controller, motion, timing, flags, item);
        fn world_dead_zone(kind: c_uint, parent: *const void, saved: u64) -> c_int =
            flag(objects_read::dead_zone(kind, parent.is_null(), saved));
        fn world_hash_record(item: *mut Item, data: *mut Data, object: *mut u8) -> c_int =
            flag(objects_read::record(record_mut(item, "item"), domains(data), Address::new(object as usize)));
        fn world_view_anchor_read() = objects_find::view_anchor_read();
        fn world_hash_find_live(map: *mut void, id: u64, mode: c_uint) -> *mut void =
            objects_find::find_live(Address::new(map as usize), id, mode).as_c().cast();
        fn world_capture_shield_time() -> c_int = flag(captures_compute::shield_time());
        fn world_capture_open(tick: u64, schema: c_uint, find: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void>, spread: c_int) -> c_int =
            flag(captures_compute::open(tick, schema, find, spread != 0));
        fn world_hash_capture_with(tick: u64, schema: c_uint, find: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void>) -> c_int =
            flag(captures_compute::capture_with(tick, schema, find));
        fn world_hash_capture(tick: u64, schema: c_uint) -> c_int = flag(captures_compute::capture(tick, schema));
        fn world_spread_step(tick: u64, first: u64, publish: u64, finish: c_int, schema: c_uint,
                             find: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void>, published: *mut c_int) -> c_int =
            spread_step_c(tick, first, publish, finish, schema, find, published);
        fn world_spread_status(out: *mut c_char, capacity: usize) -> c_int = row_length(out, capacity, rows_write::spread_status);
        fn world_nav_hash(tick: u64, out: *mut c_char, capacity: usize) -> c_int = nav_hash_c(tick, out, capacity);
        fn world_nav_status(out: *mut c_char, capacity: usize) -> c_int = nav_status_c(out, capacity);
        fn world_health_row(index: c_uint, tick: u64, out: *mut c_char, size: usize) -> c_int =
            rows_write::health_row(index, tick, slice_mut(out.cast::<u8>(), size));
        fn world_controller_row(index: c_uint, tick: u64, out: *mut c_char, size: usize) -> c_int =
            rows_write::controller_row(index, tick, slice_mut(out.cast::<u8>(), size));
    }
    lua {
        lua_world_watch = lua_export::watch;
        lua_world_detail = lua_export::detail;
        lua_world_controller = lua_export::controller;
        lua_world_health = lua_export::health;
        lua_world_banks = lua_export::banks;
        lua_world_capture = lua_export::capture_v1;
        lua_world_capture_spread = lua_export::capture_spread;
        lua_world_spread_status = lua_export::spread_status_row;
        lua_world_record = lua_export::record;
        lua_world_record_write = lua_export::record_write_row;
        lua_world_record_status = lua_export::record_status_row;
        lua_world_capture_nav_v2 = lua_export::capture_nav_v2;
        lua_world_nav_hash = lua_export::nav_hash_row;
        lua_world_nav_status = lua_export::nav_status_row;
        lua_world_static = lua_export::static_rows;
        lua_world_page = lua_export::page;
    }
    imports {
        fn reader_c() -> Option<extern "C" fn(*const void, *mut void, usize) -> c_int> = "world_hash_reader";
        fn canonical_vtable_c(vtable: usize) -> usize = "pslot_canonical_vtable(vtable)";
        fn portable_c(runtime: u64) -> u64 = "world_identity_portable(runtime)";
        fn nav_capture_c(object: usize, controller: usize, runtime: u64, s: *mut u8) -> c_int =
            "world_nav_capture(world_hash_reader, world_identity_portable, (uintptr_t)image, object, controller, runtime, (world_nav_snapshot *)s, &world_hash_stage)";
        fn nav_encode_c(s: *const u8, timing: *mut u8, motion: *mut u8, raw: *mut u8, flags: *mut c_uint) =
            "world_nav_encode((const world_nav_snapshot *)s, timing, motion, raw, flags)";
        fn dock_state_c(controller: usize, object: usize, out: *mut c_char) -> c_int =
            "dock_controller_state((unsigned char *)controller, (void *)object, out)";
        fn shield_at_c(object: usize, out: *mut c_char) -> c_int =
            "shield_state_at((unsigned char *)object, out, shield_canonical ? &shield_canonical_now : NULL)";
        fn shield_now_c(object: usize, out: *mut c_char) -> c_int = "shield_state((unsigned char *)object, out)";
        fn shield_canonical_c() -> c_int = "shield_canonical";
        fn shield_time_set_c(now: f64) = "(void)(shield_canonical_now = now)";
        fn static_now_c() -> c_int = "world_static_now";
        fn static_now_set_c() = "(void)(world_static_now = 1)";
        fn static_reset_c(tick: u64) = "(void)(world_static_now = 0, world_static_used = 0, world_static_tick = tick)";
        fn static_tick_count_c() -> c_uint = "world_static_nticks";
        fn static_tick_at_c(i: c_uint) -> u64 = "world_static_ticks[i]";
        fn static_space_c(kind: c_uint) -> c_int = "world_static_space(kind)";
        fn static_row_c(item: *const u8, object: usize) = "world_static_row((const world_hash_item *)item, (unsigned char *)object)";
        fn static_add_c(tick: u64) -> c_int = "world_static_add(tick)";
        fn static_sink_set_c() = "(void)(world_static_sink = crash_note_write)";
        fn find_live_select_c() = "(void)(world_capture_find = world_hash_find_live)";
        fn record_join_c() = "world_record_join()";
        fn discard_c() = "world_capture_discard()";
        fn run_c(tick: u64, end: c_uint) -> c_int = "world_capture_run(tick, end)";
        fn close_c(tick: u64) -> c_int = "world_capture_close(tick)";
        fn created_rows_c(map: usize) -> c_int =
            "created_capture_rows(world_capture_find, (void *)map, world_hash_created, &world_hash_created_count, WORLD_HASH_CREATED_MAX)";
        fn created_ready_c() -> c_int = "(world_hash_created != NULL)";
        fn items_ready_c() -> c_int = "(world_hash_items != NULL)";
        fn hash_init_c() -> c_int = "world_hash_init()";
        fn nav_build_open_c(total: c_uint) = "world_nav_build_open(total)";
        fn nav_layout_pins_c() -> c_int = "world_nav_layout_pins()";
        fn nav_hash_core_c(find: Option<extern "C" fn(*mut void, u64, c_uint) -> *mut void>, map: usize, out: *mut u8) -> c_int =
            "world_nav_hash_core(find, (void *)map, world_identity_portable, out)";
        fn nav_index_count_c() -> c_uint = "world_nav_index_count";
        fn nav_stage_c() -> CText = "world_nav_stage";
        fn nav_stage_set_c(text: CText) = "(void)(world_nav_stage = text)";
        fn nav_hashes_c() -> u64 = "world_nav_hashes";
        fn nav_gone_c() -> u64 = "world_nav_gone";
        fn nav_moved_c() -> u64 = "world_nav_moved";
        fn nav_last_us_c() -> u64 = "world_nav_last_us";
        fn nav_max_us_c() -> u64 = "world_nav_max_us";
        fn nav_time_note_c(us: u64) =
            "(void)(world_nav_last_us = us, world_nav_max_us = us > world_nav_max_us ? us : world_nav_max_us, ++world_nav_hashes)";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn boot_ready_c() -> c_int = "(stats.active && boot_mode && boot_phase == 3 && world_identity_installed)";
        fn issued_c() -> u64 = "stats.issued";
        fn ui_thread_c() -> u32 = "ui_thread";
        fn summary_c() -> CText = "world_hash_summary";
        fn record_arm_c(prefix: CText, keep: c_uint) -> c_int = "world_record_arm(prefix, keep)";
        fn record_write_c(tick: u64) -> c_int = "world_record_write(tick)";
        fn record_status_c(out: *mut c_char, capacity: usize) -> c_int = "world_record_status(out, capacity)";
        fn record_stage_c() -> CText = "world_record_stage";
        fn item_at_c(i: c_uint) -> *mut u8 = "(unsigned char *)world_hash_item_at(i)";
        fn changed_at_c(i: c_uint) -> c_uint = "world_hash_changed[i]";
        fn status_done_c(name: CText, out: *mut c_char, capacity: usize, n: c_int) -> c_int = "srow_done(name, out, capacity, n)";
    }
    constants {
        WORLD_HASH_CREATED_MAX = CREATED_MAX;
        WORLD_HASH_DOMAINS = DOMAINS;
        WORLD_HASH_PAGE = PAGE_ROWS;
        WORLD_TIMING_BYTES = TIMING_BYTES;
        WORLD_HASH_WATCH_MAX = WATCH_MAX;
        WORLD_RECORD_KEEP_MAX = RECORD_KEEP_MAX;
        WORLD_VIEW_DEPTH = VIEW_DEPTH;
        WORLD_DEAD_ZONE_TYPE = DEAD_ZONE_TYPE;
        WORLD_UNIVERSE = UNIVERSE_RVA;
        WORLD_CAMERA_ANCHOR = CAMERA_ANCHOR;
        DOCK_CONTROLLER_VTABLE = DOCK_VTABLE;
        MAX_PATH = lua_export::MAX_PATH;
    }
    layouts {
        type world_hash_item = Item { runtime: runtime, saved: saved, parent: parent, type: r#type, flags: flags,
            ctl: ctl, hash: hash, timing: timing, timing_length: timing_length, nav_raw: nav_raw,
            nav_raw_length: nav_raw_length };
        type world_hash_data = Data { data: data, length: length };
        type world_hash_watch = Watch { saved: saved, runtime: runtime, object: object, data: data };
        type world_class_cache = ClassCache { vtable: vtable, flags: flags };
        type world_bank_phase = BankPhase { read: read, write: write };
    }
    c_includes {
        "session/world_hash/c_kept.h";
    }
}

/// The class cache's size as C declares it.
const _: () = assert!(CLASS_CACHE == 512);
