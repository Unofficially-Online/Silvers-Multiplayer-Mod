//! The wrapper X4's four calls land in: X4's answer, else whether a walking slot's player stands at the trigger,
//! kept for the rest of that tick's walk of the trigger.
use x4::Address;
use x4::c::Opaque;
use x4::c::c_int;

use super::c_api;
use super::state::STATE;
use super::types::LAST_SLOT;

/// X4's bool is the low byte of rax.
const LOW_BYTE: u64 = 0xff;
/// A trigger's motion: three ints at this offset, the direction first and the progress last.
const TRIGGER_MOTION: usize = 0x10;
/// The motion's direction while the door closes.
const CLOSING: i32 = 3;

/// Whether a walking slot's player stands at that trigger; the answer is kept for the tick (pfdoor_slots_at).
fn slots_at(component: Opaque, trigger_at: Opaque) -> bool {
    let last = &STATE.last;
    let (component_at, at) = (Address::new(component.value()), Address::new(trigger_at.value()));
    if last.valid.get() != 0
        && last.component.get() == component_at
        && last.trigger.get() == at
        && last.tick.get() == c_api::issued()
    {
        return last.present.get() != 0;
    }
    let mut present = false;
    let mut k = 2;
    while k <= LAST_SLOT && !present {
        let player = c_api::walker_of(k);
        k += 1;
        if player.is_null() {
            continue;
        }
        c_api::count_slot_asks();
        if c_api::slot_at(player, component, trigger_at) != 0 {
            present = true;
        }
    }
    last.component.set(component_at);
    last.trigger.set(at);
    last.tick.set(c_api::issued());
    last.present.set(c_int::from(present));
    last.valid.set(1);
    if present {
        c_api::count_opened();
    }
    present
}

/// X4's four calls land here: X4's answer, else whether a walking slot stands there (pfdoor_present).
pub fn present(unused: Opaque, entity: Opaque, component: Opaque, trigger_at: Opaque) -> u64 {
    let answer = c_api::native(unused, entity, component, trigger_at);
    // a booth a second player's press locked stays closed until its carry (pilot_foot_transport)
    if c_api::installed() != 0 && c_api::door_held(component, trigger_at) != 0 {
        c_api::count_door_hit();
        let motion = Address::new(trigger_at.value()).offset(TRIGGER_MOTION).read::<[i32; 3]>();
        if motion.is_some_and(|m| m[0] == CLOSING && m[2] > 0) {
            c_api::count_door_closing();
        }
        return answer & !LOW_BYTE;
    }
    c_api::count_asks();
    if c_api::installed() != 0 && entity.value() != 0 {
        let player = Address::new(entity.value());
        if player == c_api::first_player() {
            c_api::why_own(player, component, trigger_at, c_int::from(answer & LOW_BYTE != 0));
        }
    }
    if c_api::installed() == 0 {
        return answer;
    }
    let result = if answer & LOW_BYTE == 0 && slots_at(component, trigger_at) {
        (answer & !LOW_BYTE) | 1
    } else {
        answer
    };
    // X4LS_DOOR_TRACE: a yes for the entry itself
    if c_api::entry_on() != 0 && result & LOW_BYTE != 0 {
        c_api::entry_yes(trigger_at);
    }
    result
}
