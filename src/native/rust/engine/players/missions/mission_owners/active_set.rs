//! A continued game's active missions: set by the probe at one fixed tick on every PC, read for the save, and
//! repaired after the saved claims are back (a slot whose active mission is another slot's has none).
use x4::Address;
use x4::data::mission_manager;

use super::active_apply::{active_foreign, active_put, display, is_course, mission_present};
use super::c_api::{self, sample_u64};
use super::slot1_active_apply::local_slot;
use super::state::{STATE, count};
use super::table_encode::text_write;
use super::types::{REPAIR_LIST_BYTES, SLOTS_U32};

/// Slot k has this saved active mission again (0: none); false when not armed, out of range, no such mission now
/// or another slot's; an open scope of slot k holds it too, slot 1's only outside every frame (mpp_active_set).
pub fn active_set(k: u32, id: u64) -> bool {
    if c_api::armed() == 0 || !(1..=SLOTS_U32).contains(&k) || (k == 1 && STATE.a1_open.get() != 0) {
        return false;
    }
    let mut m = Address::NULL;
    if id != 0 {
        m = c_api::mission_manager();
        if m.is_null() || !mission_present(m, id) || active_foreign(k, id) {
            return false;
        }
    }
    if id != 0 && is_course(id) {
        count(&STATE.counts.active_courses);
        if !active_set(k, 0) {
            return false;
        }
        if let Some(course) = local_course(k, local_slot(), id) {
            STATE.course.set_at(k as usize, course);
            STATE.course_base.set_at(k as usize, 0);
            if k == 1 && STATE.active_open.get() == 0 {
                active_put(m, course);
                STATE.a1_left.set(course);
            }
        }
        return true;
    }
    if k == 1 {
        if m.is_null() {
            m = c_api::mission_manager();
            if m.is_null() {
                return false;
            }
        }
        STATE.active.set_at(1, id);
        STATE.course.set_at(1, 0);
        STATE.a1_known.set(1);
        let out = if local_slot() == 1 { display(m, 1) } else { STATE.active.at(1) };
        if STATE.active_open.get() != 0 {
            STATE.active_saved.set(out); // another slot's scope holds the manager now: its leave puts this back
        } else {
            active_put(m, out);
        }
        STATE.a1_left.set(out);
        return true;
    }
    STATE.active.set_at(k as usize, id);
    STATE.course.set_at(k as usize, 0);
    if STATE.active_open.get() == k {
        if m.is_null() {
            m = c_api::mission_manager();
        }
        if !m.is_null() {
            active_put(m, id);
            if STATE.active_pres.get() != 0 {
                STATE.active_presented.set(id);
            }
        }
    }
    true
}

/// Slot k's active mission in the simulation; slot 1's before its first frame is X4's own (outside every scope
/// only). None when not armed, k out of range or the value unreadable now (mpp_active_of; C's *id = 0 first).
pub fn active_of(k: u32, id: &mut u64) -> bool {
    *id = 0;
    if c_api::armed() == 0 || !(1..=SLOTS_U32).contains(&k) {
        return false;
    }
    if k == 1 && STATE.a1_known.get() == 0 {
        let m = c_api::mission_manager();
        if m.is_null() || STATE.active_open.get() != 0 || STATE.a1_open.get() != 0 {
            return false;
        }
        return match sample_u64(m.offset(mission_manager::ACTIVE_ID)) {
            Some(value) => {
                *id = value;
                true
            }
            None => false,
        };
    }
    *id = STATE.active.at(k as usize);
    true
}

/// A continued game's repair: "k:hexid" per slot repaired, comma separated ("-" none); 0 when it does not fit
/// (mpp_active_repair).
pub fn active_repair(out: &mut [u8]) -> i32 {
    let mut list = [0u8; REPAIR_LIST_BYTES];
    let mut used = 0usize;
    if c_api::armed() != 0 && STATE.a1_open.get() == 0 {
        for k in 1..=SLOTS_U32 {
            let mut id = 0u64;
            if !active_of(k, &mut id) || id == 0 {
                continue;
            }
            let course = is_course(id);
            if (!course && !active_foreign(k, id)) || !active_set(k, if course { id } else { 0 }) {
                continue;
            }
            count(&STATE.counts.active_repaired);
            let w = text_write(&mut list, used as i32, |row| {
                row.append_text(if used != 0 { "," } else { "" }).append_uint(k).append_char(b':');
                row.format_u64(c"%llx", id);
            }) - used as i32;
            if w > 0 && (w as usize) < REPAIR_LIST_BYTES - used {
                used += w as usize;
            }
        }
    }
    let cap = out.len();
    let n = text_write(out, 0, |row| {
        if used != 0 {
            // "%s": the list's text up to its 0 (snprintf 0-ends every part)
            let end = list.iter().position(|&b| b == 0).unwrap_or(REPAIR_LIST_BYTES);
            row.append_chars(&list[..end]);
        } else {
            row.append_text("-");
        }
    });
    if n > 0 && (n as usize) < cap { n } else { 0 }
}

/// A saved course can survive only on its player's display.
pub fn local_course(slot: u32, local: u32, id: u64) -> Option<u64> {
    (local == slot).then_some(id)
}

/// A course may be removed on one client alone after continuing a save.
#[cfg(test)]
mod course_tests {
    use super::*;

    /// No client borrows another player's displayed course.
    #[test]
    fn keep_only_the_local_course() {
        for player in 1..=SLOTS_U32 {
            for local in 1..=SLOTS_U32 {
                let display = local_course(player, local, 84);
                assert_eq!(display, if player == local { Some(84) } else { None });
            }
        }
    }
}
