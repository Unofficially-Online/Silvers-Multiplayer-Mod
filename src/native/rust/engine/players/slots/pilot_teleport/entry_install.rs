//! U::Player's teleport entry (vtable slot 76) to our handler and back, through the script RNG module's slot swap.
use super::c_api;
use super::state::STATE;

/// Points the entry at ours (`on`) or back at X4's on_teleport; false when the swap refuses (ptele_install).
pub fn install(on: bool) -> bool {
    if on && STATE.installed.get() == 0 {
        if c_api::swap_entry_in() == 0 {
            return false;
        }
        STATE.installed.set(1);
    } else if !on && STATE.installed.get() != 0 {
        if c_api::swap_entry_out() == 0 {
            return false;
        }
        STATE.installed.set(0);
    }
    true
}
