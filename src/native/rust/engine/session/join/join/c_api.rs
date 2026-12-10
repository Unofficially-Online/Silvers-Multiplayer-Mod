//! What the C unit sees of the join while C code still reads it (tools/dev/rust_shell.py), and what the join's Rust
//! takes from its kept C (the join's reader). Every part but PORD stays C (session/join/join/*.h, included through
//! session/join/join_parts.h after the switch; the Lua methods in session/join/lua/join_kept_lua.h).
use x4::Row;
use x4::c::*;
use x4::data::{image, pathing_manager};

use super::orders_walk::CLASSES;
use super::state::STATE;
use super::{Classes, walk_orders, write_classes};

/// The join's reader (C's join_read: the guarded copy unless a test set another).
pub fn reader() -> Reader {
    Reader(reader_c())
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
    }
    functions {
        fn join_pord_walk(drop: c_int, v: *mut u32, n: *mut u32) -> i64 = walk_c(drop, v, n);
        fn join_pord_text(out: *mut c_char, cap: usize, v: *const u32, n: *const u32) = text_c(out, cap, v, n);
    }
    imports {
        fn reader_c() -> Option<extern "C" fn(*const void, *mut void, usize) -> c_int> = "join_read";
    }
    constants {
        JOIN_PORD_MANAGER = pathing_manager::global::INSTANCE.rva;
        JOIN_PORD_LIST = pathing_manager::ORDERS;
        JOIN_PORD_LOCK = pathing_manager::ORDER_LOCK;
        JOIN_PORD_LOCK_IAT = image::global::IMPORT_ENTER_CRITICAL_SECTION.rva;
        JOIN_PORD_UNLOCK_IAT = pathing_manager::global::ORDER_UNLOCK_IMPORT.rva;
    }
}
