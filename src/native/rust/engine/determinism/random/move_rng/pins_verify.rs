//! The pins before an arming: X4's Moves and answers are the 9.00 bytes, and the entries hold them (or ours).
use x4::{image, pin_ok};

use super::sites::{ANSWER_SITES, MOVE_SITES, answer_entry, move_entry};
use super::state::STATE;

/// Both Move pins hold and each entry holds X4's Move, or our wrapper while we are installed (C's mrng_pins).
pub fn move_pins_verify() -> bool {
    let moves = &STATE.moves;
    for (i, site) in MOVE_SITES.iter().enumerate() {
        if !pin_ok(site.head) {
            return false;
        }
        let Some(entry) = image::address(move_entry(site)).read::<usize>() else {
            return false;
        };
        if entry != site.target.entry().value()
            && !(moves.installed.get() != 0 && moves.swapped.get()[i] != 0)
        {
            return false;
        }
    }
    true
}

/// Each answer entry holds X4's answer (a plain load, as C's volatile read), then each answer's pin holds.
pub fn answer_pins_verify() -> bool {
    for site in &ANSWER_SITES {
        if image::address(answer_entry(site)).load_plain::<usize>() != site.target.entry().value() {
            return false;
        }
    }
    ANSWER_SITES.iter().all(|site| pin_ok(site.head))
}
