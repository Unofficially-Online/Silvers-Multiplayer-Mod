//! The audit: every macro of the database inside the arena, at the slot its id leads to or one probed from it.
use x4::data::macro_db;
use x4::{Address, gate, image};

use super::c_api;
use super::rows_log::{fail, note};
use super::slots_find::find;
use super::state::STATE;
use super::types::{AUDIT_EVERY, PHASE_ADMITTED, REGION_BYTES, RowKind, SLOT_BYTES};

/// Audit the database's map at `map`: counts, rows for stray macros, a failure when one is found (C's
/// ma_audit_map). A walk that ended early is counted, not a failure.
pub fn audit_map(map: Address) {
    let mut partial = 0;
    let total = c_api::audit_walk(map, &mut partial);
    let mut outside = 0u64;
    let mut misplaced = 0u64;
    let mut probed = 0u64;
    STATE.lock.with_shared(|| {
        for i in 0..total {
            let entries = STATE.audit_entries.get().expect("macro_arena audit entries");
            let entry = entries.at(i);
            let at = (entry.address as usize).wrapping_sub(STATE.base.get().value()) as u64;
            let id = entry.id;
            if at >= REGION_BYTES {
                outside += 1;
                note(RowKind::Outside, u64::from(id), 0, entry.address);
                continue;
            }
            let slot = (at / u64::from(SLOT_BYTES)) as u32;
            if slot == id {
                continue;
            }
            let table = STATE.table.get().expect("macro_arena table");
            let held = table.at(find(table, slot));
            if held.used != 0 && held.id as u32 == id {
                probed += 1;
            } else {
                misplaced += 1;
                note(RowKind::Misplaced, u64::from(id), slot, if held.used != 0 { held.id } else { 0 });
            }
        }
    });
    STATE.audit.db.set(total as u64);
    STATE.audit.outside.set(outside);
    STATE.audit.misplaced.set(misplaced);
    STATE.audit.probed.set(probed);
    STATE.audit.audits.bump();
    if partial != 0 {
        STATE.audit.partial.bump();
    }
    if outside != 0 {
        fail(c"outside");
    } else if misplaced != 0 {
        fail(c"misplaced");
    }
}

/// From the row method on the UI thread: the audit at the first admitted tick, then every AUDIT_EVERY ticks
/// (C's ma_on_drain).
pub fn on_drain() {
    if STATE.installed.get() == 0
        || !gate::active()
        || gate::boot_phase() != PHASE_ADMITTED
        || gate::tick() == 0
        || gate::tick() < STATE.audit.next_audit.get()
        || !gate::on_frame_thread()
    {
        return;
    }
    STATE.audit.next_audit.set(gate::tick().wrapping_add(AUDIT_EVERY));
    match image::read_global::<u64>(&macro_db::global::INSTANCE) {
        Some(database) if database != 0 => {
            audit_map(Address::new(database as usize).offset(macro_db::DATABASE_MAP));
        }
        _ => {}
    }
}
