//! The faction scope: X4 keeps the player's money on g_PlayerFaction, so a slot's call runs with g_PlayerFaction
//! set to the owner of that slot's ship; the research view follows it. Opened only inside an apply on the frame
//! thread, one at a time.
use x4::c::Opaque;
use x4::{Ordering, os};

use super::c_api;
use super::factions_read::slot_faction;
use super::state::STATE;

/// 1 opened: g_PlayerFaction is slot `slot`'s faction. 0 nothing to do, it is already. -1 refused: not inside an
/// apply on the frame thread, a scope open, or no faction because the slot has no ship (uitrade_scope_enter).
pub fn scope_enter(slot: u32) -> i32 {
    let counters = &STATE.counters;
    if STATE.scope.open.get() != 0
        || os::thread_id() != c_api::ui_thread()
        || c_api::replaying() == 0
        || c_api::presentation_open() != 0
        || c_api::stock_scope_slot() != 0
    {
        counters.scope_refused.fetch_add(1, Ordering::SeqCst);
        return -1;
    }
    let faction = slot_faction(slot);
    let now = c_api::player_faction();
    let Some(faction) = faction.filter(|_| !now.is_null()) else {
        counters.scope_refused.fetch_add(1, Ordering::SeqCst);
        return -1;
    };
    if faction == now {
        counters.scope_same.fetch_add(1, Ordering::SeqCst);
        return 0;
    }
    STATE.scope.saved.set(Opaque::of_value(now.value()));
    STATE.scope.faction.set(Opaque::of_value(faction.value()));
    c_api::set_player_faction(faction);
    STATE.scope.open.set(1);
    STATE.scope.slot.set(slot);
    c_api::research_view_enter(slot);
    counters.scopes.fetch_add(1, Ordering::SeqCst);
    1
}

/// Close the scope: true as it was opened; false when something changed g_PlayerFaction inside it (it is put
/// back all the same) (uitrade_scope_leave).
pub fn scope_leave() -> bool {
    if STATE.scope.open.get() == 0 {
        return true;
    }
    let ok = c_api::player_faction().value() == STATE.scope.faction.get().value();
    c_api::research_view_leave(STATE.scope.slot.get());
    STATE.scope.slot.set(0);
    c_api::set_player_faction(x4::Address::new(STATE.scope.saved.get().value()));
    STATE.scope.open.set(0);
    STATE.scope.saved.set(Opaque::NULL);
    STATE.scope.faction.set(Opaque::NULL);
    ok
}
