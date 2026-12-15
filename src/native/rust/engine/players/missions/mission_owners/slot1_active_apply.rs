//! Slot 1's active mission in the simulation: every outermost MD and AI frame outside every slot scope runs on slot
//! 1's simulation value; X4's own value between the frames is client 1's display; a Guidance frame is this
//! client's own course. Frame thread.
use x4::data::mission_manager;

use super::active_apply::{active_keep, active_put, course_keep, display, is_course, manager_now};
use super::c_api::{self, FRAME_KIND_MD, sample_into};
use super::state::{STATE, count};
use super::types::{FRAME_A1, GUIDANCE_PREFIX, SLOTS_U32};

/// This client's own player: slot k on client k, slot 1 on client 1 and without a slot (mpp_local_slot).
pub fn local_slot() -> u32 {
    if let Some(test) = STATE.local_slot_test.get() {
        return test();
    }
    let slot = c_api::stats_slot();
    if (2..=SLOTS_U32).contains(&slot) { slot } else { 1 }
}

/// The MD frame of now is the Guidance script's (mpp_frame_is_guidance).
fn frame_is_guidance() -> bool {
    c_api::frame_present() != 0
        && c_api::frame_kind() == FRAME_KIND_MD
        && c_api::frame_name().bytes().is_some_and(|name| name.starts_with(GUIDANCE_PREFIX))
}

/// An MD (md) or AI frame begins outside every scope: slot 1's simulation value, or for a Guidance frame the local
/// player's display. FRAME_A1 when a1_leave is owed (mpp_a1_enter).
pub fn a1_enter(md: bool) -> u32 {
    if c_api::armed() == 0
        || STATE.a1_open.get() != 0
        || c_api::scope_slot() != 0
        || STATE.active_open.get() != 0
        || c_api::presentation_open() != 0
        || c_api::slot_frame_thread() == 0
    {
        return 0;
    }
    let Some((m, now)) = manager_now() else {
        return 0;
    };
    // Learnt at the first frame; a change between the frames is a replayed call's.
    if STATE.a1_known.get() == 0 {
        STATE.a1_left.set(now);
        STATE.active.set_at(1, now);
        STATE.a1_known.set(1);
        if is_course(now) {
            STATE.active.set_at(1, 0);
            count(&STATE.counts.active_courses);
            if let Some(course) = super::active_set::local_course(1, local_slot(), now) {
                STATE.course.set_at(1, course);
                STATE.course_base.set_at(1, 0);
            }
        }
    } else if now != STATE.a1_left.get() {
        STATE.active.set_at(1, active_keep(m, 1, STATE.active.at(1), now));
        count(&STATE.counts.a1_outside);
    }
    let local = local_slot();
    let guidance = md && frame_is_guidance();
    STATE.a1_guidance.set(i32::from(guidance));
    let want = if guidance { display(m, local) } else { STATE.active.at(1) };
    if want != now {
        active_put(m, want);
        count(&STATE.counts.a1_swaps);
    }
    STATE.a1_put.set(want);
    sample_into(m.offset(mission_manager::ACTIVE_ID), &STATE.a1_put);
    STATE.a1_open.set(1);
    count(&STATE.counts.a1_frames);
    FRAME_A1
}

/// ...and ends: what the frame changed is slot 1's simulation value, or for a Guidance frame the local player's
/// course; X4's value is client 1's display again (on another client: the simulation's) (mpp_a1_leave).
pub fn a1_leave() {
    if STATE.a1_open.get() == 0 {
        return;
    }
    STATE.a1_open.set(0);
    let Some((m, now)) = manager_now() else {
        return;
    };
    let local = local_slot();
    if now != STATE.a1_put.get() {
        if STATE.a1_guidance.get() != 0 {
            course_keep(m, local, now);
        } else {
            let put = STATE.a1_put.get();
            if now == 0 && put != 0 && !super::active_apply::mission_present(m, put) {
                super::actor_apply::gone(put);
            }
            STATE.active.set_at(1, super::actor_apply::keep(m, STATE.active.at(1), now));
            count(&STATE.counts.a1_moved);
        }
    }
    let out = if local == 1 { display(m, 1) } else { STATE.active.at(1) };
    if out != now {
        active_put(m, out);
    }
    STATE.a1_left.set(out);
    sample_into(m.offset(mission_manager::ACTIVE_ID), &STATE.a1_left);
}
