//! Placing a macro: the slot its id leads to if free, else the next free one, with one count and row per macro
//! that could not have its own.
use x4::Address;

use super::c_api;
use super::rows_log::note;
use super::slots_find::find;
use super::state::STATE;
use super::types::{PROBES, RowKind, SLOT_BYTES, TABLE};

/// A committed, zeroed slot for `id`; NULL when none is left or the commit fails (C's ma_place).
pub fn place(id: u64) -> Address {
    let mut slot = id as u32;
    let mut collided = false;
    let mut duplicated = false;
    let mut other = 0u64;
    STATE.lock.with_exclusive(|| {
        let table = STATE.table.get().expect("macro_arena table");
        for _ in 0..PROBES {
            let at = find(table, slot);
            let mut entry = table.at(at);
            if entry.used == 0 {
                if STATE.counts.unique.get() >= (TABLE / 2) as u64 {
                    break;
                }
                entry.used = 1;
                entry.slot = slot;
                entry.id = id;
                table.set_at(at, entry);
                STATE.counts.unique.bump();
            } else if entry.id != id || entry.live != 0 {
                if !collided && !duplicated {
                    other = entry.id;
                }
                if entry.id != id {
                    collided = true;
                } else {
                    duplicated = true;
                }
                slot = slot.wrapping_add(1);
                continue;
            }
            let p = STATE.base.get().offset(u64::from(slot) as usize * SLOT_BYTES as usize);
            if !c_api::commit(p) {
                return Address::NULL;
            }
            entry.live = 1;
            table.set_at(at, entry);
            STATE.counts.live.bump();
            STATE.counts.created.bump();
            if collided {
                STATE.counts.collisions.bump();
                note(RowKind::Collision, id, slot, other);
            } else if duplicated {
                STATE.counts.duplicates.bump();
                note(RowKind::Duplicate, id, slot, other);
            }
            return p;
        }
        Address::NULL
    })
}
