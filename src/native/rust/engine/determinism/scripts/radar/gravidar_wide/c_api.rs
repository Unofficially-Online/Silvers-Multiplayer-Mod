//! The test callbacks, shared variables and C callers in the gate, posts and players modules.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{Opaque, flag, row};
use x4::data::{gravidar, gravidar_zone_group};
use x4::{Address, CText};

use super::entries_find::{self, Home};
use super::types::{
    ENTRY, GROUP, GROUPS, GROUPS_MAX, NONE, OFF, PENDING, PLANS, POOL, Plan, RECORD, RECORDS_MAX, SAVED,
    SCRATCH, SECTORS, SORT, Sorted, WIDE,
};
use super::{
    keys_order, lists_apply, lua_export, plans_cache, publish_run, site_install, sort_settle, status_write,
    x4_needs,
};

/// Read directly into the C destination. A failed or malformed vector can leave bytes there.
fn vector(at: *const c_void, stride: usize, limit: usize, bounds: *mut usize) -> c_int {
    if read_pair(at, bounds) == 0 {
        return 0;
    }
    flag(entries_find::valid(Address::new(bounds as usize).load_plain(), stride, limit))
}

/// A failed lookup leaves all outputs untouched. Only the record lookup accepts a missing index.
fn write_home(
    home: Option<Home>,
    bounds: *mut usize,
    index: *mut c_uint,
    wide: Option<*mut c_uint>,
) -> *const u8 {
    let Some(home) = home else {
        return core::ptr::null();
    };
    let output = Address::new(bounds as usize);
    output.store_plain(home.groups[0]);
    output.offset(size_of::<usize>()).store_plain(home.groups[1]);
    if wide.is_some() || !index.is_null() {
        Address::new(index as usize).store_plain(home.index);
    }
    if let Some(at) = wide {
        Address::new(at as usize).store_plain(home.wide);
    }
    home.record.as_c().cast_const()
}

/// A C caller observes the elapsed-time conversion before status_begin.
fn status(out: *mut c_char, capacity: usize) -> c_int {
    let longest = status_write::longest();
    row(out, capacity, |row| status_write::status(row, longest))
}

x4::c_api! {
    module "determinism/scripts/radar/gravidar_wide" prefix x4gw;
    functions {
        fn gwide_vector(at: *const c_void, stride: usize, limit: usize, bounds: *mut usize) -> c_int =
            vector(at, stride, limit, bounds);
        fn gwide_record_of(worker: *const u8, group: *const u8, bounds: *mut usize,
                           index: *mut c_uint) -> *const u8 =
            write_home(entries_find::record_of(Address::new(worker as usize), Address::new(group as usize)),
                       bounds, index, None);
        fn gwide_entry_home(worker: *const u8, entry: *const u8, bounds: *mut usize,
                            index: *mut c_uint, wide: *mut c_uint) -> *const u8 =
            write_home(entries_find::entry_home(Address::new(worker as usize), Address::new(entry as usize)),
                       bounds, index, Some(wide));
        fn gwide_run(ret: usize, worker: Opaque, list: Opaque) =
            lists_apply::run(Address::new(ret), worker, list);
        #[return_address] fn gwide_apply(worker: Opaque, list: Opaque, ret: Address) =
            lists_apply::run(ret, worker, list);
        fn gwide_sort_pinned() -> c_int = flag(x4_needs::sort_pinned());
        fn gwide_pinned() -> c_int = flag(x4_needs::pinned());
        fn gwide_swap(expected: i32, value: i32) -> c_int = flag(site_install::swap(expected, value));
        fn gwide_prepare() -> c_int = flag(site_install::prepare());
        fn gwide_owned() -> c_int = flag(site_install::owned());
        fn gwide_plan_flush() = plans_cache::flush();
        fn gwide_gather_raw(groups: *const u8, n: c_uint, out: *mut u64) -> c_int =
            flag(keys_order::gather_raw(Address::new(groups as usize), n as usize,
                Address::new(out as usize)));
        fn gwide_publish(worker: Opaque, reset: u8) = publish_run::publish(worker, reset);
        fn gwide_settle() -> c_int = flag(sort_settle::settle());
        fn gwide_arm(requested: c_int, gated: c_int) -> c_int =
            flag(site_install::arm(requested, gated != 0));
        fn gwide_check() -> c_int = flag(site_install::check());
        fn gwide_restore() = site_install::restore();
        fn gwide_status(out: *mut c_char, capacity: usize) -> c_int = status(out, capacity);
    }
    lua {
        lua_gravidar_wide = lua_export::arm;
        lua_gravidar_wide_status = lua_export::status;
        lua_gravidar_wide_plans = lua_export::plans;
    }
    imports {
        fn read_pair(at: *const c_void, out: *mut usize) -> c_int = "read_local(at, out, 16)";
        fn active() -> c_int = "gwide_active";
        fn active_interlocked() -> c_int = "InterlockedCompareExchange(&gwide_active, 0, 0)";
        fn set_active(value: c_int) = "InterlockedExchange(&gwide_active, value)";
        fn failures() -> i64 = "gwide_failures";
        fn clear_failures() = "gwide_failures = 0";
        fn failures_interlocked() -> i64 = "InterlockedCompareExchange64(&gwide_failures, 0, 0)";
        fn failure() = "InterlockedIncrement64(&gwide_failures)";
        fn stage() -> CText = "gwide_stage";
        fn set_stage(value: CText) = "gwide_stage = value";
        fn apply_override() -> Address = "(unsigned char *)(void *)gwide_apply_override";
        fn list_at(i: usize) -> Opaque = "gwide_lists[i]";
        fn set_list_at(i: usize, list: Opaque) = "gwide_lists[i] = list";
        fn record() -> Address = "(unsigned char *)gwide_record";
        fn set_record(at: Address) = "gwide_record = at";
        fn inner() -> Address = "(unsigned char *)(void *)gwide_inner";
        fn has_marks() -> c_int = "gwide_scan_marks != NULL";
        fn scan_marks(worker: Address, count: c_uint, marks: *mut u8) -> c_int =
            "gwide_scan_marks(worker, count, marks)";
        fn gather(groups: Address, count: c_uint) -> c_int =
            "gwide_gather_fn(groups, count, gwide_now_runtime)";
        fn snapshot(offset: usize, group: Address, bytes: usize) =
            "memcpy(gwide_scratch + offset, group, bytes)";
        fn replace(groups: Address, bytes: usize) = "memcpy(groups, gwide_scratch, bytes)";
        fn clear_plans() = "memset(gwide_plans, 0, sizeof(gwide_plans))";
        fn plan_table() -> Address = "(unsigned char *)gwide_plan_table";
        fn set_plan_table(value: Address) = "gwide_plan_table = value";
        fn sealed() -> c_int = "world_identity_sealed";
        fn epoch() -> i64 = "(int64_t)world_id_epoch";
        fn identity_count() -> i64 = "(int64_t)world_identity_count";
        fn identities() -> Address = "(unsigned char *)world_identities";
        fn portable() -> c_int = "world_key_portable()";
        fn generation() -> u64 = "world_identity_generation()";
        fn identity_key(runtime: u64, klass: *mut c_uint) -> u64 =
            "gwide_key_test ? gwide_key_test(runtime, klass) : world_identity_key(runtime, klass)";
        fn gated() -> c_int = "gravidar_installed";
        fn identity_installed() -> c_int = "world_identity_installed";
        fn accept_ui() -> c_int = "accept_ui()";
    }
    c_vars {
        mode: c_int = "gwide_mode";
        armed: c_int = "gwide_armed";
        installed: c_int = "gwide_installed";
        restored: c_int = "gwide_restored";
        permuted: c_int = "gwide_permuted";
        plan_on: c_int = "gwide_plan_on";
        original_rel: i32 = "gwide_original_rel";
        patched_rel: i32 = "gwide_patched_rel";
        pending: c_uint = "gwide_pending";
        last: c_uint = "gwide_last";
        sorted_count: c_uint = "gwide_sorted_count";
        perm_used: c_uint = "gwide_perm_used";
        hint: usize = "gwide_hint";
        calls: u64 = "gwide_calls";
        kept: u64 = "gwide_kept";
        entries: u64 = "gwide_entries";
        flushes: u64 = "gwide_flushes";
        direct: u64 = "gwide_direct";
        max: u64 = "gwide_max";
        late: u64 = "gwide_late";
        sorts: u64 = "gwide_sorts";
        settles: u64 = "gwide_settles";
        moved: u64 = "gwide_moved";
        sectors: u64 = "gwide_sectors";
        unmapped: u64 = "gwide_unmapped";
        order_hash: u64 = "gwide_order_hash";
        unnamed_now: u64 = "gwide_unnamed_now";
        sort_qpc: u64 = "gwide_sort_qpc";
        step_qpc: u64 = "gwide_step_qpc";
        step_qpc_max: u64 = "gwide_step_qpc_max";
        plan_hits: u64 = "gwide_plan_hits";
        plan_misses: u64 = "gwide_plan_misses";
        plan_flushes: u64 = "gwide_plan_flushes";
        plan_asks: u64 = "gwide_plan_asks";
        plan_generation: u64 = "gwide_plan_generation";
        plan_epoch: i64 = "gwide_plan_epoch";
        plan_count: i64 = "gwide_plan_count";
        plan_used: u32 = "gwide_plan_used";
        indices: [c_uint; 1024] = "gwide_indices";
        sorted: [Sorted; 4096] = "gwide_sorted";
        perm: [u32; 65536] = "gwide_perm";
        rank: [u32; 4096] = "gwide_rank";
        keys: [u64; 4096] = "gwide_keys";
        now_runtime: [u64; 4096] = "gwide_now_runtime";
        classes: [u8; 4096] = "gwide_classes";
        plans: [Plan; 8192] = "gwide_plans";
        plan_runtime: [u64; 131072] = "gwide_plan_runtime";
        plan_key: [u64; 131072] = "gwide_plan_key";
        plan_perm: [u32; 131072] = "gwide_plan_perm";
        plan_class: [u8; 131072] = "gwide_plan_class";
    }
    constants {
        GWIDE_SITE = x4_needs::SITE;
        GWIDE_APPLY = gravidar::proposed::function::APPLY_GROUP_LIST.rva;
        GWIDE_APPLY_SIZE = x4_needs::APPLY_BYTES;
        GWIDE_RECORD = RECORD;
        GWIDE_GROUP = GROUP;
        GWIDE_ENTRY = ENTRY;
        GWIDE_NEAR = gravidar_zone_group::NEAR;
        GWIDE_WIDE = gravidar_zone_group::WIDE;
        GWIDE_RECORDS_MAX = RECORDS_MAX;
        GWIDE_GROUPS_MAX = GROUPS_MAX;
        GWIDE_THUNK = x4_needs::THUNK;
        GWIDE_PENDING = PENDING;
        GWIDE_SORT_SECTORS = SECTORS;
        GWIDE_SORT_GROUPS = GROUPS;
        GWIDE_SORT_SCRATCH = SCRATCH;
        GWIDE_MODE_OFF = OFF;
        GWIDE_MODE_WIDE = WIDE;
        GWIDE_MODE_SORT = SORT;
        GWIDE_PLANS = PLANS;
        GWIDE_PLAN_POOL = POOL;
        WORLD_KEY_SAVED = SAVED;
        WORLD_KEY_NONE = NONE;
    }
    layouts {
        type gwide_sorted_t = Sorted {
            record: record, begin: begin, end: end, zones: zones, first: first, count: count
        };
        type gwide_plan_t = Plan {
            first: first, cap: cap, n: n, moved: moved, unnamed: unnamed, generation: generation
        };
    }
    c_includes {
        "determinism/scripts/radar/gravidar_wide/c_shared_hint.h";
        "determinism/scripts/radar/gravidar_wide/c_shared_order.h";
        "determinism/scripts/radar/gravidar_wide/c_shared_plans.h";
        "determinism/scripts/radar/gravidar_wide/c_shared_gather.h";
        "determinism/scripts/radar/gravidar_wide/c_shared_marks.h";
    }
}
