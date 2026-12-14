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
    c_api::count_asks();
    if answer & LOW_BYTE != 0 || c_api::installed() == 0 {
        return answer;
    }
    if slots_at(component, trigger_at) { (answer & !LOW_BYTE) | 1 } else { answer }
}
