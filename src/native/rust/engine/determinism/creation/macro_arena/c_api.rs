//! What the C unit sees of macro arena while C code still reads it (tools/dev/rust_shell.py). The reservation
//! and its commits, the stubs, the call rewrites, the pins, the arming, the check and the restore stay C
//! (c_kept*.h).
use x4::c::{Opaque, Volatile, c_char, c_int, c_uint};
use x4::data::{r#macro, memory, xml_node};
use x4::{Address, Row, image};

use super::state::STATE;
use super::types::{
    AUDIT_ENTRIES, AUDIT_EVERY, AuditEntry, Entry, PROBES, REGION_BYTES, RING, RowCells, SLOT_BYTES, TABLE,
    TABLE_BITS,
};
use super::{audits_compute, ids_compute, lua_export, routes_apply, slots_find, slots_place, status_write};

/// X4's allocation: size, three unused pointers, alignment (C's ma_alloc_fn).
pub type AllocFn = extern "C" fn(usize, Opaque, Opaque, Opaque, u32) -> Opaque;
/// X4's free (C's ma_free_fn).
pub type FreeFn = extern "C" fn(Opaque);
/// X4's attribute reader: node, attribute id, fallback string -> the attribute's string or the fallback (C's
/// ma_attr_fn).
pub type AttrFn = extern "C" fn(*const u8, u32, *const u8) -> *const u8;

/// The node's attribute `key` as a string, or `fallback`: the tests' reader when set, else X4's at 0xccff0.
pub fn attribute(node: Address, key: u32, fallback: Address) -> Address {
    let read = match STATE.attr.get() {
        Some(test) => test,
        None => image::address(xml_node::proposed::rva::ATTRIBUTE_CCFF0)
            .as_c_fn::<AttrFn>()
            .expect("attribute reader"),
    };
    Address::new(read(node.as_c(), key, fallback.as_c()) as usize)
}

/// X4's heap allocation of `size` bytes at the macro site's alignment: the tests' stand-in when set (C's
/// ma_heap_alloc).
pub fn heap_alloc(size: usize) -> Address {
    let allocate = match STATE.native_alloc.get() {
        Some(test) => test,
        None => memory::function::ALLOCATE.entry().as_c_fn::<AllocFn>().expect("allocate"),
    };
    let none = Opaque::of_value(0);
    Address::new(allocate(size, none, none, none, memory::proposed::ALLOCATE_ALIGNMENT).value())
}

/// X4's free of `p`: the tests' stand-in when set.
pub fn native_free(p: Address) {
    let free = match STATE.native_free.get() {
        Some(test) => test,
        None => image::address(memory::proposed::rva::FREE).as_c_fn::<FreeFn>().expect("free"),
    };
    free(Opaque::of_value(p.value()));
}

/// Commit and zero the slot at `p` (kept C ma_commit); false when Windows refuses.
pub fn commit(p: Address) -> bool {
    commit_c(p) != 0
}

/// Walk the database map at `map` into the audit entries (order_canon's ao_walk); `partial` set when it ended
/// early. C passes the entries' pointer as it is, NULL included.
pub fn audit_walk(map: Address, partial: &mut c_int) -> usize {
    let entries = STATE.audit_entries.get().map_or(core::ptr::null_mut(), |table| table.as_ptr());
    ao_walk_c(map, entries, AUDIT_ENTRIES, partial)
}

/// The kept C arming (C's ma_arm).
pub fn arm() -> i32 {
    arm_c()
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// The address of entry `index` of the slot table as C sees it (C's `&ma_table[at]`).
fn entry_pointer(index: usize) -> *mut Entry {
    STATE.table.get().expect("macro_arena table").as_ptr().wrapping_add(index)
}

x4::c_api! {
    module "determinism/creation/macro_arena" prefix x4marena;
    state {
        ma_installed: c_int = STATE.installed;
        ma_restored: c_int = STATE.restored;
        ma_free_kept: c_int = STATE.free_kept;
        ma_done: c_uint = STATE.done;
        ma_page: Address = STATE.page;
        ma_base: Address = STATE.base;
        ma_table: *mut Entry = STATE.table;
        ma_ring: *mut RowCells = STATE.ring;
        ma_audit_entries: *mut AuditEntry = STATE.audit_entries;
        ma_rows: Volatile<i64> = STATE.rows;
        ma_failures: Volatile<i64> = STATE.failures;
        ma_created: u64 = STATE.counts.created;
        ma_freed: u64 = STATE.counts.freed;
        ma_live: u64 = STATE.counts.live;
        ma_ui: u64 = STATE.counts.ui;
        ma_fallback: u64 = STATE.counts.fallback;
        ma_collisions: u64 = STATE.counts.collisions;
        ma_duplicates: u64 = STATE.counts.duplicates;
        ma_unique: u64 = STATE.counts.unique;
        ma_bad_free: u64 = STATE.counts.bad_free;
        ma_db: u64 = STATE.audit.db;
        ma_outside: u64 = STATE.audit.outside;
        ma_misplaced: u64 = STATE.audit.misplaced;
        ma_probed: u64 = STATE.audit.probed;
        ma_audits: u64 = STATE.audit.audits;
        ma_partial: u64 = STATE.audit.partial;
        ma_next_audit: u64 = STATE.audit.next_audit;
        ma_stage: *const c_char = STATE.stage;
        ma_native_alloc: Option<extern "C" fn(usize, Opaque, Opaque, Opaque, u32) -> Opaque> = STATE.native_alloc;
        ma_native_free: Option<extern "C" fn(Opaque)> = STATE.native_free;
        ma_attr: Option<extern "C" fn(*const u8, u32, *const u8) -> *const u8> = STATE.attr;
    }
    functions {
        fn ma_hash_lower(text: *const c_char, length: usize) -> u64 =
            ids_compute::hash_lower(Address::new(text as usize), length);
        fn ma_predict(node: *const u8, macro_template: *const u8) -> u64 =
            ids_compute::predict(Address::new(node as usize), Address::new(macro_template as usize));
        fn ma_find(slot: u32) -> *mut Entry = entry_pointer(slots_find::find(STATE.table.get().expect("macro_arena table"), slot));
        fn ma_place(id: u64) -> Opaque = Opaque::of_value(slots_place::place(id).value());
        fn ma_alloc_entry(size: usize, node: *const u8, macro_template: *const u8) -> Opaque = {
            Opaque::of_value(
                routes_apply::alloc_apply(size, Address::new(node as usize), Address::new(macro_template as usize)).value(),
            )
        };
        fn ma_ui_entry(size: usize) -> Opaque = Opaque::of_value(routes_apply::ui_apply(size).value());
        fn ma_free_entry(p: Opaque) = routes_apply::free_apply(Address::new(p.value()));
        fn ma_audit_map(map: *const u8) = audits_compute::audit_map(Address::new(map as usize));
        fn ma_on_drain() = audits_compute::on_drain();
        fn ma_row(index: u64, out: *mut c_char, capacity: usize) -> c_int = {
            let mut row = Row::begin_c(out, capacity);
            status_write::row_write(index, &mut row)
        };
        fn ma_status(out: *mut c_char, capacity: usize) -> c_int = x4::c::row(out, capacity, status_write::status_write);
    }
    lua {
        lua_macro_arena = lua_export::macro_arena;
        lua_macro_arena_status = lua_export::macro_arena_status;
        lua_macro_arena_row = lua_export::macro_arena_row;
    }
    imports {
        fn commit_c(p: Address) -> c_int = "ma_commit(p)";
        fn ao_walk_c(map: Address, entries: *mut AuditEntry, room: usize, partial: &mut c_int) -> usize =
            "ao_walk(map, entries, room, partial)";
        fn arm_c() -> c_int = "ma_arm()";
        fn accept_ui_c() -> c_int = "accept_ui()";
    }
    constants {
        MA_SLOT = SLOT_BYTES;
        MA_REGION = REGION_BYTES;
        MA_TABLE_BITS = TABLE_BITS;
        MA_TABLE = TABLE;
        MA_PROBES = PROBES;
        MA_RING = RING;
        MA_AUDIT_EVERY = AUDIT_EVERY;
        MA_ID = r#macro::NAME;
        MA_NAME_ATTR = xml_node::proposed::ATTRIBUTE_NAME;
        MA_FREE = memory::proposed::rva::FREE;
        MA_ATTR = xml_node::proposed::rva::ATTRIBUTE_CCFF0;
        AO_MAX = AUDIT_ENTRIES;
    }
    layouts {
        type ma_entry_t = Entry { id: id, slot: slot, used: used, live: live };
        type ma_row_t = RowCells { ready: ready, tick: tick, id: id, other: other, slot: slot, kind: kind };
        type ao_entry_t = AuditEntry { address: address, id: id };
    }
    c_includes {
        "determinism/creation/macro_arena/c_kept_memory.h";
        "determinism/creation/macro_arena/c_kept.h";
    }
}
