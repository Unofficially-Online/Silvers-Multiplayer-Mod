//! gate.md_presentation_help: the help rule on or off, after the arm.

use super::state::STATE;

/// The help rule on (`on` != 0) or off; false before the arm (C: mdp_help).
pub fn help(on: i32) -> bool {
    if STATE.armed.get() == 0 {
        return false;
    }
    STATE.help_on.set(i32::from(on != 0));
    true
}
