//! The three routes X4 calls through the stubs: the database's macro allocation (into its slot), the UI's
//! temporary macro (to the heap) and the destructor's free (arena pointers kept, the rest to X4's free).
use x4::Address;

use super::c_api;
use super::ids_compute::predict;
use super::rows_log::{fail, note};
use super::slots_find::find;
use super::slots_place::place;
use super::state::STATE;
use super::types::{REGION_BYTES, RowKind, SLOT_BYTES};

/// At 0xa2e7e0: the macro's slot when `size` is a slot's and one is left, else X4's heap with a row and a
/// failure (C's ma_alloc_entry).
pub fn alloc_apply(size: usize, node: Address, template: Address) -> Address {
    let id = predict(node, template);
    let p = if size == SLOT_BYTES as usize { place(id) } else { Address::NULL };
    if !p.is_null() {
        return p;
    }
    STATE.counts.fallback.bump();
    note(RowKind::Fallback, id, id as u32, 0);
    fail(c"fallback");
    c_api::heap_alloc(size)
}

/// At 0x8d21d2: SetClusterBackground's temporary macro, on X4's heap (C's ma_ui_entry).
pub fn ui_apply(size: usize) -> Address {
    STATE.counts.ui.bump();
    note(RowKind::Ui, 0, 0, 0);
    c_api::heap_alloc(size)
}

/// At 0xa27148, for as long as the process lives: an arena pointer frees its slot's entry, anything else goes
/// to X4's free (C's ma_free_entry).
pub fn free_apply(p: Address) {
    let base = STATE.base.get();
    let at = p.value().wrapping_sub(base.value()) as u64;
    if !base.is_null() && at < REGION_BYTES {
        STATE.lock.with_exclusive(|| {
            let table = STATE.table.get().expect("macro_arena table");
            let index = find(table, (at / u64::from(SLOT_BYTES)) as u32);
            let mut entry = table.at(index);
            if entry.used != 0 && entry.live != 0 {
                entry.live = 0;
                table.set_at(index, entry);
                STATE.counts.live.drop_one();
                STATE.counts.freed.bump();
            } else {
                STATE.counts.bad_free.bump();
            }
        });
        return;
    }
    c_api::native_free(p);
}
