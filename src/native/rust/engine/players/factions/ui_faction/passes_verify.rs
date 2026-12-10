//! Every pass (frame thread): neither a faction scope nor the view is open between frames.
use x4::CText;

use super::c_api;
use super::state::STATE;
use super::view_set;

/// True when nothing is left open; else it is closed, the reason kept and the replay stops (uifac_pass).
pub fn pass(tick: u64) -> bool {
    if !STATE.armed.is_set() {
        return true;
    }
    if STATE.view_open.is_set() {
        view_set::restore();
        STATE.why.set(CText::of(c"ui_faction_view_open"));
        return false;
    }
    if c_api::trade_scope_open() != 0 {
        c_api::trade_scope_leave();
        STATE.why.set(CText::of(c"ui_faction_scope_open"));
        return false;
    }
    if c_api::settings_pass(tick) == 0 {
        STATE.why.set(c_api::settings_why());
        return false;
    }
    true
}
