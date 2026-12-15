//! Who walks, and X4's test for a walking slot's player at a trigger: its flag, the trigger's filter, the room, and
//! the cylinder round the trigger with the player's place from GetTransformRelativeTo.
use x4::Address;
use x4::c::Opaque;
use x4::c::{c_int, c_uint};
use x4::data::{entity, trigger};
use x4::guard::{self, Filter};

use super::c_api;
use super::cylinder_resolve::{excess, in_cylinder};
use super::types::{BOX_FLOATS, MATRIX_FLOATS, Matrix};

/// The guarded part's answer: X4's filter refused the player.
const FILTERED: c_int = -1;
/// The guarded part's answer: the player stands in another room than the trigger's component.
const OTHER_ROOM: c_int = -2;

/// The player of slot k when it walks, else null (pfdoor_walker; C's pfdoor_walker_of by default).
pub extern "C" fn walker(k: c_uint) -> Address {
    if c_api::walking_fpc(k) != 0 && c_api::slot_walking(k) != 0 && c_api::slot_dead(k) == 0 {
        c_api::slot_player(k)
    } else {
        Address::NULL
    }
}

/// The part C runs under its access-violation guard: 1 in, 0 far, FILTERED, OTHER_ROOM.
fn ask(
    player: Address,
    component: Opaque,
    at: Address,
    filter: u64,
    b: &[f32; BOX_FLOATS],
    now: f64,
) -> c_int {
    let mut m = Matrix { m: [0.0; MATRIX_FLOATS] };
    c_api::identity(&mut m);
    let guarded = guard::catch(Filter::AccessViolation, || {
        if filter != 0 && c_api::filter_accepts(player, at.offset(trigger::proposed::FILTER_ARGUMENT)) == 0 {
            return None;
        }
        let mine = c_api::room_of(player);
        let theirs = c_api::room_of(Address::new(component.value()));
        c_api::relative(player, &mut m, now, component);
        Some((mine, theirs))
    });
    let (mine, theirs) = match guarded {
        Ok(Some(rooms)) => rooms,
        Ok(None) => return FILTERED,
        Err(_) => return 0,
    };
    let place = [m.m[0], m.m[1], m.m[2]];
    let answer =
        if mine.is_null() || mine != theirs { OTHER_ROOM } else { c_int::from(in_cylinder(&place, b)) };
    c_api::why_guest(player, component, mine, theirs, answer, excess(&place, b));
    answer
}

/// X4's test for a walking slot's player: 1 when it stands at the trigger (pfdoor_slot_near; C's pfdoor_slot_at).
pub extern "C" fn slot_near(player: Address, component: Opaque, trigger_at: Opaque) -> c_int {
    let mut now = 0.0f64;
    if c_api::relative_set() == 0
        || c_api::room_set() == 0
        || c_api::filter_set() == 0
        || c_api::time_set() == 0
        || c_api::time_now(&mut now) == 0
    {
        return 0;
    }
    let at = Address::new(trigger_at.value());
    let Some(flags) = player.offset(entity::FLAGS).read::<u32>() else {
        return 0;
    };
    if flags & entity::proposed::FLAG_NO_TRIGGER != 0 {
        return 0;
    }
    let Some(filter) = at.offset(trigger::proposed::FILTER).read::<u64>() else {
        return 0;
    };
    let Some(record) = at.offset(trigger::proposed::BOX).read::<u64>() else {
        return 0;
    };
    let mut b = [0f32; BOX_FLOATS];
    if record == 0 || !Address::new(record as usize).read_slice(&mut b) {
        return 0;
    }
    let answer = ask(player, component, at, filter, &b, now);
    if answer < 0 {
        if answer == OTHER_ROOM {
            c_api::count_other_room();
        }
        return 0;
    }
    if answer == 0 {
        c_api::count_far();
    }
    answer
}
