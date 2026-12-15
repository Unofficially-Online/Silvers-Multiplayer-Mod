//! Arming: claims DropInventory and the recorded exports on the UI guard (gate.ui_inventory, after gate.ui_replay
//! and gate.ui_guard, before the first tick).
use x4::CText;

use super::c_api;
use super::entries_find::entry_of;
use super::state::{STATE, clear};
use super::types::{CALLS, NO_INDEX};

/// Arming refused for `name`: the reason "ui_inventory_<why>:<name>", every claim taken back (uiinv_arm_refuse).
fn refuse(name: CText, why: CText) -> bool {
    c_api::arm_why_write(why, name);
    STATE.why.set(c_api::arm_why_text());
    c_api::unclaim();
    STATE.drop_index.set(NO_INDEX);
    STATE.call_index.fill(NO_INDEX);
    false
}

/// Claims DropInventory and the recorded exports on the guard: true, or false and the reason in `why`
/// (uiinv_arm).
pub fn arm() -> bool {
    STATE.armed.set(false);
    STATE.scope_open.set(false);
    STATE.drop_index.set(NO_INDEX);
    c_api::unclaim();
    STATE.call_index.fill(NO_INDEX);
    if c_api::replay_armed() == 0 || c_api::inventory_family() == 0 {
        STATE.why.set(CText::of(c"needs_family"));
        return false;
    }
    if c_api::guard_armed() == 0 {
        STATE.why.set(CText::of(c"needs_ui_guard"));
        return false;
    }
    let drop = CText::of(c"DropInventory");
    let drop_index = entry_of(drop);
    STATE.drop_index.set(drop_index);
    if drop_index == NO_INDEX {
        return refuse(drop, CText::of(c"guard_entry"));
    }
    if c_api::claim(drop_index) == 0 {
        return refuse(drop, c_api::claim_why());
    }
    for c in 0..CALLS {
        let name = c_api::call_name(c);
        let index = entry_of(name);
        STATE.call_index.set_at(c, index);
        if index == NO_INDEX {
            return refuse(name, CText::of(c"guard_entry"));
        }
        if c_api::claim(index) == 0 {
            return refuse(name, c_api::claim_why());
        }
    }
    let counts = &STATE.counts;
    clear(&counts.drop_parts);
    for counter in
        [&counts.drops_captured, &counts.drops_refused, &counts.scopes, &counts.recorded, &counts.lost]
    {
        clear(counter);
    }
    STATE.armed.set(true);
    STATE.why.set(CText::of(c"-"));
    true
}
