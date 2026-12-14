//! The "controller changed" stop: what the pass found of X4's PlayerController, its ship and the input object.
use x4::c::c_char;
use x4::{Address, CText, Row};

use super::c_api;
use super::state::{CHANGED_BYTES, STATE};
use super::{fail, read_input, read_ship};

/// "none", "held" or "other" for what the pass found against what it holds ("-" when unreadable).
fn seen(found: Option<Address>, held: Address, absent: &'static str) -> &'static str {
    match found {
        None => absent,
        Some(found) if found == held => "held",
        Some(_) => "other",
    }
}

/// pnat_fail_changed: the text into pnat_changed, then the stage stock_controller_changed; always false.
pub fn fail_changed(controller: Address, dead: i32, foot: i32) -> bool {
    let ship = if controller.is_null() { None } else { read_ship(controller) };
    let input = read_input();
    let ctl = if controller.is_null() { "none" } else { seen(Some(controller), c_api::controller(), "none") };
    let mut text = [0u8; CHANGED_BYTES];
    {
        let mut row = Row::begin(&mut text[..]);
        row.append_text("ctl:").append_text(ctl);
        row.append_text("/ship:").append_text(seen(ship, c_api::ship(), "-"));
        row.append_text("/input:").append_text(seen(input, c_api::input(), "-"));
        row.append_text("/dead:").append_int(dead).append_text("/foot:").append_int(foot);
        row.append_text("/suit:").append_int(c_api::in_suit());
    }
    STATE.changed.set(text.map(|b| b as c_char));
    fail(CText::of(c"stock_controller_changed"))
}
