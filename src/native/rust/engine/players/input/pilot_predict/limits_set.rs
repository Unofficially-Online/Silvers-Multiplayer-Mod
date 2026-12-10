//! The dynamic step rate switched (frame.h's predict_rate_switched, core/tick_rate.h): the models' largest changes
//! per step scale with the step.
use super::state::STATE;
use super::types::AXES;

/// predict_rate_switched: every slot's up and down limits times from_hz / to_hz (nothing for 0 or no change).
pub fn rate_switched(from_hz: u32, to_hz: u32) {
    if from_hz == 0 || to_hz == 0 || from_hz == to_hz {
        return;
    }
    let f = f64::from(from_hz) / f64::from(to_hz);
    STATE.slots.with_mut(|slots| {
        for p in slots.iter_mut() {
            for i in 0..AXES {
                p.model.up[i] *= f;
                p.model.down[i] *= f;
            }
        }
    });
}
