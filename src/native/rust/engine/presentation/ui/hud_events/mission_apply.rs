//! The active mission: X4's mission info update and an objective hint event posted again in this client's
//! presentation scope, so the HUD's mission panel shows this player's mission (every client, one tick).
use x4::data::{mission_manager, mission_objective_hint_update_event};
use x4::guard::{self, Filter};
use x4::{Address, CText, gate, image};

use super::c_api::{self, Mission};
use super::event_apply::{own_slot, refuse};
use super::pins_verify::mission_pins;
use super::state::STATE;
use super::types::{HINT_ALIGNMENT, HINT_BYTES, HINT_MISSION};

/// 1: both events were posted (C: hudev_mission).
pub fn mission() -> bool {
    if !gate::on_frame_thread() {
        return refuse(CText::of(c"thread"));
    }
    if !mission_pins() {
        return refuse(CText::of(c"mission_pins"));
    }
    let own = own_slot();
    let calls = Mission::current();
    let manager = calls.manager();
    let mut now = 0.0f64;
    let Some(manager) = manager.filter(|_| calls.now(&mut now)) else {
        return refuse(CText::of(c"manager"));
    };
    if c_api::scope_slot() != 0 || c_api::present_open() != 0 {
        return refuse(CText::of(c"scope"));
    }
    let in_range = own >= 2 && own <= c_api::SLOTS as i32;
    let scoped = in_range && calls.enter();
    if own >= 2 && !scoped {
        // Not presenting its slot: X4's own mission would be shown again.
        return refuse(CText::of(c"present"));
    }
    let (rng, word) = c_api::rng_hold();
    let mut id = 0u64;
    let mut posted = false;
    let fault = guard::catch(Filter::AccessViolation, || {
        id = c_api::sample_read_u64(Address::of(manager).offset(mission_manager::ACTIVE_ID));
        calls.info(manager);
        if let Some(event) = calls.allocate(HINT_BYTES, HINT_ALIGNMENT) {
            let event = Address::of(event);
            event.store_plain([0u8; HINT_BYTES]);
            event
                .store_plain(image::address(mission_objective_hint_update_event::global::VTABLE.rva).value());
            event.offset(HINT_MISSION).store_plain(id);
            calls.post(manager, event, now);
            posted = true;
        }
    })
    .is_err();
    c_api::rng_back(rng, word);
    if scoped {
        calls.leave();
    }
    if fault {
        STATE.mission_ok.set(false);
        return refuse(CText::of(c"mission_fault"));
    }
    if !posted {
        return refuse(CText::of(c"allocate"));
    }
    STATE.missions.set(STATE.missions.get().wrapping_add(1));
    STATE.mission_shown.set(id);
    STATE.why.set(CText::of(c"-"));
    true
}
