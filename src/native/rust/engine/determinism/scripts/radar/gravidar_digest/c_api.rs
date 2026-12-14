//! What the C unit sees of the Gravidar digest while C code still reads it (tools/dev/rust_shell.py).
use core::ffi::{c_char, c_int};

use x4::Address;
use x4::Row;
use x4::c::{Volatile, flag};

use super::lua_export as methods;
use super::state::{DigestRow, Last, NODE_CAP, RING, ROW_TICKS_MAX, SECTOR_CAP, STATE, TABLE};
use super::{changes_log, digest_arm, frame_compute, rows_write, status_write, units_read};

/// World identity key class: the key is a created object's (C's WORLD_KEY_CREATED).
pub const KEY_CREATED: u32 = 1;
/// World identity key class: the object has no portable key (C's WORLD_KEY_NONE).
pub const KEY_NONE: u32 = 2;

x4::c_api! {
    module "determinism/scripts/radar/gravidar_digest" prefix x4gdig;
    state {
        gdig_armed: i32 = STATE.armed;
        gdig_row_ticks: u32 = STATE.row_ticks;
        gdig_tick: u64 = STATE.tick;
        gdig_units: u64 = STATE.units;
        gdig_unmapped: u64 = STATE.unmapped;
        gdig_factors: u64 = STATE.factors;
        gdig_times: u64 = STATE.times;
        gdig_classes: u64 = STATE.classes;
        gdig_active: [u64; 2] = STATE.active;
        gdig_active_digest: [u64; 2] = STATE.active_digest;
        gdig_active_unmapped: [u64; 2] = STATE.active_unmapped;
        gdig_passive: u64 = STATE.passive;
        gdig_sectors: u64 = STATE.sectors;
        gdig_sector_unmapped: u64 = STATE.sector_unmapped;
        gdig_deadlines: u64 = STATE.deadlines;
        gdig_attention: u64 = STATE.attention;
        gdig_table_count: u64 = STATE.table_count;
        gdig_table_full: u64 = STATE.table_full;
        gdig_row_drop: u64 = STATE.row_drop;
        gdig_table: *mut Last = STATE.table;
        gdig_ring: *mut DigestRow = STATE.ring;
        gdig_rows: Volatile<i64> = STATE.rows;
        gdig_stage: *const c_char = STATE.stage;
    }
    functions {
        fn gdig_arm(rows: f64) -> c_int = flag(digest_arm::arm(rows));
        fn gdig_frame() -> c_int = flag(frame_compute::frame_compute());
        fn gdig_mix(x: u64) -> u64 = changes_log::mix(x);
        fn gdig_status(out: *mut c_char, capacity: usize) -> c_int = status_write::status(&mut Row::begin_c(out, capacity));
        fn gdig_row(index: u64, out: *mut c_char, capacity: usize) -> c_int = rows_write::row(&mut Row::begin_c(out, capacity), index);
        fn gdig_tree(head: *const u8, visit: Option<extern "C" fn(Address) -> c_int>) -> c_int = flag(units_read::tree_walk(Address::new(head as usize), &mut |unit| visit.expect("gdig_tree visit")(unit) != 0));
    }
    lua {
        lua_gravidar_digest = methods::gravidar_digest;
        lua_gravidar_digest_frame = methods::gravidar_digest_frame;
        lua_gravidar_digest_row = methods::gravidar_digest_row;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn world_key(runtime: u64, class: &mut u32) -> u64 = "world_identity_key(runtime, class)";
    }
    constants {
        GDIG_NODE_CAP = NODE_CAP;
        GDIG_SECTOR_CAP = SECTOR_CAP;
        GDIG_TABLE = TABLE;
        GDIG_RING = RING;
        GDIG_ROW_TICKS_MAX = ROW_TICKS_MAX;
        WORLD_KEY_CREATED = KEY_CREATED;
        WORLD_KEY_NONE = KEY_NONE;
    }
    layouts {
        type gdig_last_t = Last { key: key, times: times, factor: factor, extra: extra, kind: kind };
        type gdig_row_t = DigestRow { tick: tick, key: key, v: v, factor: factor, extra: extra, kind: kind, klass: klass, first: first };
    }
}
