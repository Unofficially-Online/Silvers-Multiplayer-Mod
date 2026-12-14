//! Settle every saved record, including successful records preceding a refused sort.
use x4::data::gravidar;
use x4::sync::X4Lock;
use x4::{Address, CText, os};

use super::c_api as c;
use super::groups_move::undo;
use super::state::{add, fail, table};
use super::x4_needs;

/// A moved or unreadable vector does not prevent restoring the remaining records.
fn restore_all() -> i32 {
    let mut result = 1;
    for index in (0..c::sorted_count.get() as usize).rev() {
        if !undo(table(&c::sorted).at(index)) {
            result = -1;
        }
    }
    c::perm_used.set(0);
    c::sorted_count.set(0);
    c::permuted.set(0);
    add(&c::settles, 1);
    result
}

/// Return one for a completed settle, zero for a busy pass, or minus one for changed groups.
pub fn settle_worker(worker: Address) -> i32 {
    if c::permuted.get() == 0 {
        return 1;
    }
    let start = os::performance_counter() as u64;
    let result = X4Lock::at(worker.offset(gravidar::READY_LOCK)).plain(|| {
        if worker.offset(gravidar::IDLE).load_plain::<u8>() != 1 {
            return 0;
        }
        X4Lock::at(worker.offset(gravidar::SECTOR_LIST_LOCK)).plain(restore_all)
    });
    if result != 0 {
        let spent = (os::performance_counter() as u64).wrapping_sub(start);
        add(&c::sort_qpc, spent);
        add(&c::step_qpc, spent);
        if c::step_qpc.get() > c::step_qpc_max.get() {
            c::step_qpc_max.set(c::step_qpc.get());
        }
    }
    if result < 0 {
        c::set_stage(CText::of(c"sort_changed"));
    }
    result
}

/// Settle the wide groups before the round-robin wrapper restores sector order.
pub fn settle() -> bool {
    if c::permuted.get() == 0 {
        return true;
    }
    let worker = x4_needs::worker();
    let result = if worker.is_null() { -1 } else { settle_worker(worker) };
    if result == 1 {
        return true;
    }
    if result == 0 {
        c::set_stage(CText::of(c"sort_busy"));
    }
    fail(c::stage());
    false
}
