//! Which entries' rows name their Lua arguments: AddUITriggeredEvent (screen and control) and SignalObject (the
//! signal). Computed at the arming.
use super::c_api;
use super::state::STATE;
use super::types::{ARGS_NONE, ARGS_SIGNAL, ARGS_UI_EVENT, KIND_LUA, MAX};

/// uiguard_args_kind for every entry of the table (uiguard_kinds).
pub fn compute_kinds() {
    let mut i = 0;
    while i < c_api::guard_count() && (i as usize) < MAX {
        let kind = if c_api::entry_kind(i) != KIND_LUA {
            ARGS_NONE
        } else {
            // strcmp of a NULL name faults in C: so does this.
            let name = c_api::entry_name(i).bytes().expect("uiguard_tab[i].name");
            if name == b"AddUITriggeredEvent" {
                ARGS_UI_EVENT
            } else if name == b"SignalObject" {
                ARGS_SIGNAL
            } else {
                ARGS_NONE
            }
        };
        STATE.args_kind.set_at(i as usize, kind);
        i += 1;
    }
}
