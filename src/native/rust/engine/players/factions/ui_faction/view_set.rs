//! The faction view (factions mode, this client's own menus only): X4's player faction is this client's slot
//! faction while a stock menu function the Lua half wraps runs, so the stock queries answer the slot's own faction.
//! UI thread, local phase only; a pass never finds it open.
use x4::Address;
use x4::Ordering::SeqCst;

use super::c_api;
use super::state::STATE;

/// X4's player faction as the simulation knows it, the view's saved one while the view is open
/// (uifac_player_faction).
pub fn player_faction() -> Address {
    if c_api::present_open() != 0 {
        c_api::present_canonical()
    } else if c_api::present_sim_slot() != 0 {
        c_api::present_sim_saved()
    } else if STATE.view_open.is_set() {
        STATE.view_saved.get()
    } else {
        c_api::player_faction()
    }
}

/// A slot's faction against X4's player faction (uifac_slot_relation).
pub enum Relation {
    /// The slot has no faction (no ship).
    None,
    /// The player faction (coop, slot 1).
    Same(Address),
    /// Another faction.
    Other(Address),
}

impl Relation {
    /// C's answer: -1 none, 0 the same, 1 another.
    pub fn value(&self) -> i32 {
        match self {
            Relation::None => -1,
            Relation::Same(_) => 0,
            Relation::Other(_) => 1,
        }
    }

    /// The slot's faction (NULL for none).
    pub fn faction(&self) -> Address {
        match self {
            Relation::None => Address::NULL,
            Relation::Same(f) | Relation::Other(f) => *f,
        }
    }
}

/// Slot k's faction against X4's player faction (uifac_slot_relation).
pub fn slot_relation(slot: u32) -> Relation {
    let faction = c_api::slot_faction(slot);
    if faction.is_null() {
        return Relation::None;
    }
    if faction == player_faction() { Relation::Same(faction) } else { Relation::Other(faction) }
}

/// Opens the view: 1 opened, 2 open already (the outer call closes it), 0 not needed, -1 refused
/// (uifac_view_enter).
pub fn enter() -> i32 {
    if STATE.view_open.is_set() && x4::os::thread_id() == c_api::ui_thread() {
        STATE.views_nested.fetch_add(1, SeqCst);
        return 2;
    }
    if !STATE.armed.is_set()
        || c_api::trade_scope_open() != 0
        || x4::os::thread_id() != c_api::ui_thread()
        || c_api::replaying() != 0
        || c_api::replay_stopped() != 0
        || c_api::scope_slot() != 0
        || c_api::local_phase() == 0
    {
        STATE.views_refused.fetch_add(1, SeqCst);
        return -1;
    }
    let slot = c_api::capture_slot();
    let relation = slot_relation(slot);
    let faction = match relation {
        Relation::None => {
            STATE.views_refused.fetch_add(1, SeqCst);
            return -1;
        }
        Relation::Same(_) => return 0,
        Relation::Other(f) => f,
    };
    STATE.view_saved.set(c_api::player_faction());
    STATE.view_faction.set(faction);
    c_api::set_player_faction(faction);
    STATE.view_open.set(true);
    // the slot's own settings in X4's player's fields
    STATE
        .view_settings
        .set(c_api::settings_armed() != 0 && c_api::settings_view_enter(c_api::capture_slot()) != 0);
    STATE.views.fetch_add(1, SeqCst);
    1
}

/// Closes the view and puts X4's player faction back: 1 as it was opened or nothing open; 0 when it changed
/// inside (put back all the same; the replay stops) (uifac_view_leave).
pub fn restore() -> i32 {
    if !STATE.view_open.is_set() {
        return 1;
    }
    let held = if STATE.view_settings.is_set() { c_api::settings_view_leave() != 0 } else { true };
    STATE.view_settings.set(false);
    let ok = c_api::player_faction() == STATE.view_faction.get() && held;
    c_api::set_player_faction(STATE.view_saved.get());
    STATE.view_open.set(false);
    // C's `saved = faction = NULL`: the right one first
    STATE.view_faction.set(Address::NULL);
    STATE.view_saved.set(Address::NULL);
    i32::from(ok)
}
