//! The prediction made h ticks ago against the pose sampled now (frame.h's predict_check): the error statistics of
//! every kind (UI thread, slot 6).
use super::display_smooth::stat_add;
use super::pose_measure::distance;
use super::rotation_compose::angle;
use super::state::{ANGLE_EDGES, POSITION_EDGES};
use super::types::{Entry, Slot, kind};

/// predict_check: adds the errors of the predictions made for `now` (h ticks ago, in the same parent) to `p`.
pub fn check(p: &mut Slot, now: &Entry, horizon: u32) {
    if now.predicted == 0 || now.made.wrapping_add(u64::from(horizon)) != now.tick {
        return;
    }
    if now.pframe != now.frame {
        p.skipped += 1;
        return;
    }
    for k in 0..kind::KINDS {
        let dp = distance(&now.made_pose[k], &now.sim);
        let da = angle(&now.made_pose[k].r, &now.sim.r);
        stat_add(&mut p.pos[k], dp, &POSITION_EDGES);
        stat_add(&mut p.ang[k], da, &ANGLE_EDGES);
        if k == kind::MODEL {
            p.last_pos = dp;
            p.last_ang = da;
        }
    }
    p.checked += 1;
}
