//! The display scope's leave: the poses, the follow and render_ahead's targets back, in reverse order.
use super::c_api;
use super::state::STATE;

/// Close the scope when open (C: ophud_leave).
pub fn leave() {
    if !STATE.open.is_set() {
        return;
    }
    if c_api::more_leave_set() != 0 {
        c_api::more_leave();
    }
    c_api::follow_leave(STATE.followed.get());
    c_api::present_leave(STATE.presented.get());
    STATE.open.set(false);
    STATE.followed.set(0);
    STATE.presented.set(0);
}
