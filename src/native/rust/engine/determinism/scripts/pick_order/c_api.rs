//! What the C unit sees of Pick order while C code still reads it (tools/dev/rust_shell.py): the pick the kept C
//! entry calls, the table orders and the walk the tests call, the rows, and the calls into the kept C arming, the
//! pick table and loadout_order.h's successor.
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{Volatile, flag};
use x4::data::random;
use x4::{Address, Row};

use super::picks_apply::apply_pick;
use super::rows_write::{write_row, write_status};
use super::state::STATE;
use super::tables_read::{read_pool, read_tree};
use super::types::{CHUNKS, MAX, Mode, NOT_HELD, RING, RowCells, TARGETS};
use super::walks_find::find_walked;
use super::{lua_export, window_set};

/// X4's plain generator: an int below the bound from the thread's random word (C's po_rng_plain_fn).
pub type PlainFn = extern "C" fn(u32) -> u32;
/// X4's generator with a state (C's po_rng_state_fn).
pub type StateFn = extern "C" fn(*mut c_void, u32) -> u32;

/// One draw below `total` for pick copy `target` (C's po_draw): the state generator when the copy takes a state and
/// one is given, else the plain one (the tests' stand-ins when set).
pub fn draw(target: u32, total: i32, state: Address) -> u32 {
    if target_takes_state_c(target) != 0 && !state.is_null() {
        let function = STATE.state.get().unwrap_or_else(|| {
            x4::image::address(random::function::I32_STATE.rva)
                .as_c_fn::<StateFn>()
                .expect("pick_order: X4's state generator")
        });
        return function(state.as_c().cast::<c_void>(), total as u32);
    }
    let function = STATE.plain.get().unwrap_or_else(|| {
        x4::image::address(random::proposed::function::INT_RANGE.rva)
            .as_c_fn::<PlainFn>()
            .expect("pick_order: X4's plain generator")
    });
    function(total as u32)
}

/// loadout_order.h's ll_next: a map node's successor.
pub fn next_node(node: Address) -> Address {
    Address::new(next_c(node.as_c().cast_const()) as usize)
}

/// The RVA of pick copy `target` (the kept C table po_targets).
pub fn target_rva(target: u32) -> u32 {
    target_rva_c(target)
}

/// A Lua method may act now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// The kept C arming (c_kept_arm.h): stubs and patches in place, the mode set; true when armed.
pub fn arm(mode: Mode) -> bool {
    arm_c(mode.0) != 0
}

/// C's po_pool / po_tree answer: the count, or 0xffffffff.
fn held(count: Option<usize>) -> c_uint {
    count.map_or(NOT_HELD, |count| count as c_uint)
}

/// C's po_row: 0 without a ring or past the rows (the out buffer untouched), else the row.
fn row_c(index: u64, out: *mut c_char, capacity: usize) -> c_int {
    let count = STATE.rows.load(core::sync::atomic::Ordering::SeqCst);
    let Some(ring) = STATE.ring.get() else {
        return 0;
    };
    if index as i64 >= count {
        return 0;
    }
    write_row(&mut Row::begin_c(out, capacity), &ring, index, count)
}

x4::c_api! {
    module "determinism/scripts/pick_order" prefix x4po;
    state {
        po_mode: c_int = STATE.mode;
        po_installed: c_int = STATE.installed;
        po_restored: c_int = STATE.restored;
        po_done: c_uint = STATE.done;
        po_ring: *mut RowCells = STATE.ring;
        po_rows: Volatile<i64> = STATE.rows;
        po_failures: Volatile<i64> = STATE.failures;
        po_from: u64 = STATE.window_from;
        po_to: u64 = STATE.window_to;
        po_picks: u64 = STATE.picks;
        po_moved: u64 = STATE.moved;
        po_small: u64 = STATE.small;
        po_stage: *const c_char = STATE.stage;
        po_plain: Option<extern "C" fn(u32) -> u32> = STATE.plain;
        po_state: Option<extern "C" fn(*mut c_void, u32) -> u32> = STATE.state;
    }
    functions {
        fn po_pool(map: *const u8, nodes: *mut *const u8, room: c_uint) -> c_uint =
            held(read_pool(Address::new(map as usize), x4::c::slice_mut(nodes.cast::<Address>(), room as usize)));
        fn po_tree(map: *mut u8, nodes: *mut *const u8, room: c_uint) -> c_uint =
            held(read_tree(Address::new(map as usize), x4::c::slice_mut(nodes.cast::<Address>(), room as usize)));
        fn po_walk(nodes: *mut *const u8, count: c_uint, r: i32) -> *const u8 =
            find_walked(x4::c::refer_slice(nodes.cast::<Address>().cast_const(), count as usize), r)
                .map_or(core::ptr::null(), |node| node.as_c().cast_const());
        fn po_pick(target: c_uint, caller: u32, map: *mut u8, state: *mut c_void) -> u64 =
            apply_pick(target, caller, Address::new(map as usize), Address::new(state as usize));
        fn po_window(from: u64, to: u64) -> c_int = flag(window_set::set_window(from, to));
        fn po_row(index: u64, out: *mut c_char, capacity: usize) -> c_int = row_c(index, out, capacity);
        fn po_status(out: *mut c_char, capacity: usize) -> c_int = write_status(&mut Row::begin_c(out, capacity));
    }
    lua {
        lua_pick_order = lua_export::pick_order;
        lua_pick_order_status = lua_export::pick_order_status;
        lua_pick_order_row = lua_export::pick_order_row;
    }
    imports {
        fn next_c(node: *const u8) -> *mut u8 = "ll_next(node)";
        fn target_takes_state_c(target: c_uint) -> c_int = "po_targets[target].state";
        fn target_rva_c(target: c_uint) -> u32 = "po_targets[target].rva";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn arm_c(mode: c_int) -> c_int = "po_arm(mode)";
    }
    constants {
        PO_TARGETS = TARGETS;
        PO_RING = RING;
        PO_MAX = MAX;
        PO_CHUNKS = CHUNKS;
        PO_OFF = Mode::OFF.0;
        PO_OBSERVE = Mode::OBSERVE.0;
        PO_CANONICAL = Mode::CANONICAL.0;
    }
    layouts {
        type po_row_t = RowCells {
            ready: ready, tick: tick, caller: caller, size: size, total: total, draw: draw, target: target,
            native: native, canon: canon, mode: mode, moved: moved
        };
    }
    c_includes {
        "determinism/scripts/pick_order/c_kept.h";
        "determinism/scripts/pick_order/c_kept_arm.h";
    }
}
