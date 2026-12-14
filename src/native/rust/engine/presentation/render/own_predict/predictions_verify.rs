//! The check of a prediction that came due: each predictor's position and angle error against the simulated pose,
//! into the slot's statistics.
use super::c_api::{self, PREDICT_KINDS, PREDICTOR_DISPLAY, PREDICTOR_MODEL};
use super::poses_compute;
use super::slot::{Entry, Slot};
use super::state::STATE;

/// Scores the predictions made for `now` when it came due (C's opred_check); the drawn pose's errors -1 if none.
pub fn check(p: &mut Slot, now: &Entry) {
    p.checked_now = 0;
    p.last_shown_ang = -1.0;
    p.last_shown_pos = -1.0;
    if now.predicted == 0 || now.made + u64::from(STATE.arming.horizon.get()) != now.tick {
        return;
    }
    for k in 0..PREDICT_KINDS {
        if k == PREDICTOR_DISPLAY && now.display_valid == 0 {
            continue;
        }
        let dp = c_api::distance(&now.made_pose[k], &now.sim);
        let da = c_api::angle(&now.made_pose[k].r, &now.sim.r);
        poses_compute::stat_add(&mut p.pos[k], dp, Some(c_api::pos_edges()));
        poses_compute::stat_add(&mut p.ang[k], da, None);
        if k == PREDICTOR_MODEL {
            p.last_pos = dp;
            p.last_ang = da;
        }
        if k == PREDICTOR_DISPLAY {
            p.last_shown_pos = dp;
            p.last_shown_ang = da;
        }
    }
    p.old_pos = if now.old_valid != 0 { c_api::distance(&now.made_old, &now.sim) } else { p.last_pos };
    p.old_ang = if now.old_valid != 0 { c_api::angle(&now.made_old.r, &now.sim.r) } else { p.last_ang };
    p.checked += 1;
    p.checked_now = 1;
}
