//! Arming the prediction before the window (frame.h's predict_arm): needs the armed piloting prototype. The wire
//! source predicts this client's slot with the wire delay as horizon (a horizon given must equal it); the script
//! source predicts every slot with horizon 1..30. A rerun after a UI reload gets the same answer.
use x4::CText;

use super::c_api;
use super::model_fit::reset as model_reset;
use super::state::STATE;
use super::types::{HORIZON_MAX, RING, SOURCE_SCRIPT, SOURCE_WIRE, Slot, TAU_MAX_MS, mode};

/// predict_arm: arms `arm_mode` with `horizon` steps and `tau_ms`; true when armed (or already armed the same way).
pub fn arm(arm_mode: i32, horizon: u32, tau_ms: u32) -> bool {
    let source = c_api::pilot_source();
    if STATE.armed.get() != 0 {
        return arm_mode == STATE.mode.get()
            && (horizon == STATE.horizon.get() || (horizon == 0 && source == SOURCE_WIRE))
            && tau_ms == STATE.tau_ms.get()
            && c_api::gate_active() != 0;
    }
    if (arm_mode != mode::OBSERVE && arm_mode != mode::PRESENT)
        || c_api::pilot_armed() == 0
        || c_api::gate_active() == 0
        || tau_ms > TAU_MAX_MS
    {
        return false;
    }
    let own_slot_valid = || {
        let slot = c_api::gate_slot();
        slot >= 1 && slot <= c_api::slot_count()
    };
    if arm_mode == mode::PRESENT && (!c_api::render_split() || !own_slot_valid() || !c_api::pins()) {
        STATE.stage.set(CText::of(c"present_refused"));
        return false;
    }
    let mut horizon = horizon;
    if source == SOURCE_WIRE {
        let delay = c_api::pilot_delay();
        if horizon != 0 && horizon != delay {
            return false;
        }
        horizon = delay;
        if !own_slot_valid() {
            return false;
        }
    } else if source != SOURCE_SCRIPT || horizon == 0 {
        return false;
    }
    if horizon < 1 || horizon as usize > HORIZON_MAX || horizon as usize >= RING / 2 {
        return false;
    }
    let count = c_api::slot_count();
    let own = c_api::gate_slot();
    STATE.slots.with_mut(|slots| {
        slots.fill(Slot::ZERO);
        for i in 0..count {
            let p = &mut slots[i as usize];
            p.enabled = u32::from(source == SOURCE_SCRIPT || i + 1 == own);
            model_reset(&mut p.model);
        }
    });
    STATE.mode.set(arm_mode);
    STATE.horizon.set(horizon);
    STATE.tau_ms.set(tau_ms);
    STATE.frames.set(0);
    STATE.last_tick.set(0);
    c_api::present_close();
    STATE.camera.samples.set(0);
    STATE.camera.cached.set(0);
    STATE.camera.on_ship.set(0);
    STATE.camera.unreadable.set(0);
    STATE.armed.set(1);
    STATE.stage.set(CText::of(c"armed"));
    true
}
