//! Slot 10: the table of this client's own guns at the aim of its sample now goes up while X4 draws, and down
//! after it.
use core::ffi::c_char;

use x4::Row;

use super::aim_resolve::{aim_now, space};
use super::c_api::{self, GUNS, PILOT_SLOTS};
use super::joints_compute::{ik, to_gun};
use super::joints_read::collect;
use super::sample_compute::refresh;
use super::sample_latch::{fresh, own};
use super::state::STATE;
use super::types::{Gun, Last};

/// Adds one to a counter of the state.
fn bump(counter: &x4::Cell<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// The first own gun's joints as found, once: "type:min:max,..." (paimp_note_dofs).
fn note_dofs(gun: &Gun) {
    if STATE.dofs_seen.at(0) != b'-' as c_char || gun.count == 0 {
        return;
    }
    // C's snprintf calls write into the buffer itself: start from its bytes, write them back whole.
    let mut text = STATE.dofs_seen.get().map(|b| b as u8);
    {
        let mut row = Row::begin(&mut text);
        for (k, joint) in gun.j.iter().take(gun.count as usize).enumerate() {
            if !row.fits() {
                break;
            }
            row.append_text(if k != 0 { "," } else { "" }).append_int(joint.r#type);
            row.append_text(":").append_fixed(f64::from(joint.lo), 4);
            row.append_text(":").append_fixed(f64::from(joint.hi), 4);
        }
    }
    STATE.dofs_seen.set(text.map(|b| b as c_char));
}

/// Slot 10, before the original (frame thread): this client's own guns at the aim of its sample now; true when
/// the table is up (paimp_enter).
pub fn enter() -> bool {
    if !STATE.armed.is_set()
        || c_api::paim_armed() == 0
        || x4::os::thread_id() != c_api::ui_thread()
        || STATE.active.is_set()
    {
        return false;
    }
    let slot = own();
    STATE.gun_count.set(0);
    bump(&STATE.frames);
    if !(1..=PILOT_SLOTS).contains(&slot) || c_api::fire_leased(slot) == 0 {
        return false;
    }
    let space = if fresh() { space(slot) } else { x4::c::Opaque::NULL };
    if space.is_null() {
        bump(&STATE.stale);
        return false;
    }
    refresh(slot);
    STATE.active.set(true);
    let mut i = 0;
    while i < c_api::fire_count(slot) && (i as usize) < GUNS {
        let (object, foreign) = c_api::fire_gun(slot, i);
        i += 1;
        if foreign || object.is_null() {
            continue;
        }
        let g = STATE.gun_count.get() as usize;
        let mut gun = Gun::ZEROED;
        gun.gun = object;
        STATE.guns.set_at(g, gun);
        bump(&STATE.guns_seen);
        if !collect(g) {
            bump(&STATE.shape);
            continue;
        }
        note_dofs(&STATE.guns.at(g));
        STATE.gun_count.set(g as u32 + 1); // in the table from here: its values answer the solve's trial reads
        let mut aim = [0.0f32; 3];
        let mut locked = false;
        if !aim_now(slot, object, space, Some(&mut aim), &mut locked) {
            let mut gun = STATE.guns.at(g);
            gun.count = 0;
            STATE.guns.set_at(g, gun);
            bump(&STATE.rest);
            continue; // at rest: as simulated
        }
        let mut gun = STATE.guns.at(g);
        gun.locked = i32::from(locked);
        STATE.guns.set_at(g, gun);
        let solved = match to_gun(object, space, &aim) {
            Some(local) => ik(g, &local),
            None => false,
        };
        if !solved {
            let mut gun = STATE.guns.at(g);
            gun.count = 0;
            STATE.guns.set_at(g, gun);
            bump(&STATE.unsolved);
            continue;
        }
        let mut gun = STATE.guns.at(g);
        gun.shown = 1;
        STATE.guns.set_at(g, gun);
        bump(&STATE.shown);
        bump(if locked { &STATE.locks } else { &STATE.points });
        if STATE.gun_count.get() == 1 {
            let mut last = Last {
                tick: c_api::stats_issued(),
                count: gun.count,
                locked: i32::from(locked),
                ..STATE.last.get()
            };
            for k in 0..gun.count as usize {
                last.shown[k] = gun.j[k].value;
                last.sim[k] = gun.j[k].sim;
            }
            STATE.last.set(last);
        }
    }
    if STATE.gun_count.get() == 0 {
        STATE.active.set(false);
        return false;
    }
    true
}

/// Slot 10, after the original: the table down when `entered` (paimp_leave).
pub fn leave(entered: bool) {
    if entered {
        STATE.active.set(false);
        STATE.gun_count.set(0);
    }
}
