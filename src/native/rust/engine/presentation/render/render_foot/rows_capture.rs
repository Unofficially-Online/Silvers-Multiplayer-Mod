//! Capture the frame while the original render call's substitutions are still installed.
use x4::Address;

use super::types::{Bank, PEOPLE, Person, SLOTS, Trace};
use super::{animations_read, c_api, control_arm, players_read, rooms_compute, x4_needs};

/// Keep the two frequency reads and integer arithmetic of each timestamp.
fn elapsed(clock: extern "C" fn() -> i64) -> i64 {
    if c_api::frequency() > 0 {
        clock().wrapping_sub(c_api::start()).wrapping_mul(1_000_000) / c_api::frequency()
    } else {
        0
    }
}

/// The first zone ends the search, including when its camera pose is not usable.
fn camera(row: &Trace, bank: u32) -> Option<Address> {
    let mut bytes: Bank = [0; size_of::<Bank>()];
    let count = c_api::read_table(bank, &mut bytes)?;
    for i in 1..count {
        let key = c_api::entry_key(bytes.as_ptr(), i);
        if key.is_null() || (key != c_api::zone() && c_api::is_zone(key) == 0) {
            continue;
        }
        let pose = c_api::entry_pose(&bytes, i);
        if c_api::finite(&pose) {
            for j in 0..3 {
                row.cam.set_at(j, pose[j]);
                row.fwd.set_at(j, pose[12 + j]);
            }
            row.cam_ok.set(1);
        }
        return Some(key);
    }
    None
}

/// Sample what the frame actually showed, including an optional zone position.
fn figure(person: &Person, id: u64, bank: u32, zone: Option<Address>) {
    let object = c_api::live(id);
    if object.is_null() || !c_api::npc(object) {
        return;
    }
    let view = c_api::view_cache(object, bank);
    let Some(block) = c_api::non_null(view.offset(x4_needs::BLOCK)) else {
        return;
    };
    let Some(pose) = c_api::sample_pose(block).filter(c_api::finite) else {
        return;
    };
    person.local.set([pose[0], pose[1], pose[2]]);
    person.yaw.set(rooms_compute::yaw(&pose));
    person.ok.set(1);
    if let Some(zone) = zone
        && let Some(frame) = rooms_compute::in_zone(object, bank, zone)
    {
        person.zone.set(frame.t.map(|x| x as f32));
    }
    animations_read::read(object, person);
}

/// A named slot still contributes its player data when the figure has gone.
fn people(row: &Trace, bank: u32, zone: Option<Address>) {
    let own = control_arm::own();
    for slot in 1..=SLOTS {
        if usize::from(row.people.get()) >= PEOPLE {
            break;
        }
        let id = c_api::figure_id(slot);
        if id == 0 || slot == own {
            continue;
        }
        let person = &row.p[usize::from(row.people.get())];
        row.slot.set_at(usize::from(row.people.get()), slot as u8);
        row.people.set(row.people.get() + 1);
        person.id.set((id & 0xff_ffff) as u32);
        person.drawn.set(c_api::drawn(slot));
        figure(person, id, bank, zone);
        if let Some(place) = players_read::place(slot) {
            person.player.set([place[0], place[1], place[2]]);
            person.player_yaw.set(rooms_compute::yaw(&place));
            person.player_ok.set(1);
        }
        person.ground.set(players_read::ground(slot).map_or(-1, |(flag, _)| flag));
        person.lift.set(c_api::drawn_lift(slot));
    }
}

/// Reserve before clearing the ring entry, then publish each field in capture order.
pub fn frame() {
    if c_api::rows_on() == 0
        || c_api::has_ring() == 0
        || c_api::armed() == 0
        || c_api::active_interlocked() == 0
        || c_api::session_active() == 0
    {
        return;
    }
    let Some(bank) = c_api::read_bank() else {
        return;
    };
    let seq = c_api::reserve().wrapping_sub(1);
    let row = c_api::new_row(seq);
    row.seq.set(seq);
    row.tick.set(c_api::issued());
    row.kind.set(if c_api::mid_open() != 0 { 2 } else { u8::from(c_api::frame_open() != 0) });
    row.us.set(elapsed(c_api::qpc));
    row.present_us.set(elapsed(c_api::present));
    row.mode.set(control_arm::now() as u8);
    row.s_world.set(c_api::world_offset() as f32);
    row.s_camera.set(c_api::camera_offset() as f32);
    row.walking.set(c_api::walk_own() as u8);
    let zone = camera(row, bank);
    people(row, bank, zone);
    c_api::bump_rows_n();
}
