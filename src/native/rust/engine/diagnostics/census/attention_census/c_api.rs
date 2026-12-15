//! What the C unit sees of the attention census while C code still reads it (tools/dev/rust_shell.py).
use core::ffi::{c_char, c_int};

use x4::Row;
use x4::c::flag;

use super::lua_export as methods;
use super::state::{CACHE, CLASSES, Class, LEVELS, PAIRS, Pair, SECTORS, STATE, Sector};
use super::{components_count as count, rows_write as rows, status_write as status};

x4::c_api! {
    module "diagnostics/census/attention_census" prefix x4acen;
    state {
        acen_classes: [Class; 2048] = STATE.classes;
        acen_sectors: [Sector; 1024] = STATE.sectors;
        acen_pairs: [Pair; 16384] = STATE.pairs;
        acen_class_count: u32 = STATE.class_count;
        acen_sector_count: u32 = STATE.sector_count;
        acen_pair_count: u32 = STATE.pair_count;
        acen_every: u32 = STATE.every;
        acen_levels: [u32; 12] = STATE.levels;
        acen_tick: u64 = STATE.tick;
        acen_total: u64 = STATE.total;
        acen_faults: u64 = STATE.faults;
        acen_full: [u64; 3] = STATE.full;
        acen_us: u64 = STATE.micros;
        acen_runs: u64 = STATE.runs;
        acen_registry: *mut u8 = STATE.registry;
        acen_block_slots: u32 = STATE.block_slots;
        acen_sector_vt: usize = STATE.sector_vtable;
    }
    functions {
        fn acen_arm(every: f64) -> c_int = flag(count::arm(every));
        fn acen_run(tick: u64) -> c_int = flag(count::run(tick));
        fn acen_status(out: *mut c_char, capacity: usize) -> c_int = status::status(&mut Row::begin_c(out, capacity));
        fn acen_row(index: u32, out: *mut c_char, capacity: usize) -> c_int = rows::row(&mut Row::begin_c(out, capacity), index);
    }
    lua {
        lua_attention_census = methods::attention_census;
        lua_attention_census_run = methods::attention_census_run;
        lua_attention_census_row = methods::attention_census_row;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn world_key(runtime: u64, class: &mut u32) -> u64 = "world_identity_key(runtime, class)";
    }
    constants {
        ACEN_LEVELS = LEVELS;
        ACEN_CLASSES = CLASSES;
        ACEN_SECTORS = SECTORS;
        ACEN_PAIRS = PAIRS;
        ACEN_CACHE = CACHE;
    }
    layouts {
        type acen_class = Class { vtable: vtable, levels: levels };
        type acen_sector = Sector { sector: sector, runtime: runtime, levels: levels, used: used };
        type acen_pair = Pair { sector: sector, vtable: vtable, levels: levels };
    }
}
