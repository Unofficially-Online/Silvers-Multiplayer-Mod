//! The scopes: client k's presentation scope (the faction tree exchange at its entry and exit) and the build scope
//! around the simulation's update of a container a player's own faction owns (SIMULATION-AFFECTING).
use x4::c::Opaque;
use x4::data::faction_table;
use x4::{Address, CText, Ordering, image};

use super::answers_resolve::pool_faction;
use super::c_api;
use super::state::STATE;
use super::tree_read::{listed, named};
use super::tree_write::exchange;
use super::types::{LAST_SLOT, PLAYER_ID};

/// The tree's anchor in X4's faction table (or a C test's); null when there is none (fpres_anchor).
fn anchor() -> Address {
    if let Some(test) = STATE.anchor_test.get() {
        return test();
    }
    let base = c_api::pnat_base();
    if base.is_null() {
        return Address::NULL;
    }
    match image::address_in(base, faction_table::global::INSTANCE.rva).read::<u64>() {
        Some(table) if table != 0 => {
            Address::new(table as usize).offset(faction_table::proposed::TREE_ANCHOR)
        }
        _ => Address::NULL,
    }
}

/// One refusal of the scope's entry: its reason, counted; always false.
fn refuse(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    STATE.refused.fetch_add(1, Ordering::SeqCst);
    false
}

/// In pres_enter, last: the slot's faction in the player faction's place; true when it is (fpres_enter).
pub fn enter(slot: u32) -> bool {
    if STATE.armed.is_set() && x4::os::thread_id() == c_api::ui_thread() {
        STATE.view_slot.set(slot); // every slot, slot 1 too: company vision's local company
    }
    if !STATE.armed.is_set() || c_api::open() != 0 {
        return false;
    }
    let cell = c_api::cell();
    let own = c_api::slot_faction(slot);
    let player = if cell.is_null() { Address::NULL } else { Address::new(cell.load_plain::<usize>()) };
    if own.is_null() || player.is_null() {
        return refuse(c"no_faction");
    }
    if own == player {
        return false; // coop, or slot 1: its faction is the player faction
    }
    let anchor = anchor();
    if anchor.is_null() {
        return refuse(c"no_table");
    }
    if !named(player, PLAYER_ID) {
        return refuse(c"player_name");
    }
    if !listed(anchor, player) || !listed(anchor, own) {
        return refuse(c"not_listed");
    }
    exchange(anchor, c_api::node_of(player), c_api::node_of(own));
    c_api::set_canonical(Opaque::of_value(player.value()));
    STATE.own.set(own);
    STATE.anchor_open.set(anchor);
    STATE.cell_open.set(cell);
    cell.store_plain::<usize>(own.value());
    c_api::set_open(1);
    STATE.slot_last.set(slot);
    STATE.swaps.fetch_add(1, Ordering::SeqCst);
    true
}

/// In pres_leave, first: every byte back (fpres_leave).
pub fn leave() {
    STATE.view_slot.set(0);
    if c_api::open() == 0 {
        return;
    }
    let (cell, own, anchor) = (STATE.cell_open.get(), STATE.own.get(), STATE.anchor_open.get());
    if cell.load_plain::<usize>() != own.value() {
        STATE.changed.fetch_add(1, Ordering::SeqCst);
    }
    let canonical = Address::new(c_api::canonical().value());
    exchange(anchor, c_api::node_of(canonical), c_api::node_of(own));
    cell.store_plain::<usize>(canonical.value());
    let canonical = Address::new(c_api::canonical().value());
    if !named(canonical, PLAYER_ID) || !listed(anchor, canonical) || !listed(anchor, STATE.own.get()) {
        STATE.why.set(CText::of(c"broken"));
        STATE.broken.fetch_add(1, Ordering::SeqCst);
    }
    c_api::set_open(0);
    c_api::set_canonical(Opaque::NULL);
    STATE.own.set(Address::NULL);
    STATE.anchor_open.set(Address::NULL);
    STATE.cell_open.set(Address::NULL);
}

/// Around the simulation's update of a container: its owner as X4's player faction when that is a slot's own
/// faction; true opened (fpres_sim_enter). Frame thread only, not inside another scope.
pub fn sim_enter(container: Opaque) -> bool {
    if !STATE.armed.is_set()
        || c_api::open() != 0
        || c_api::sim_slot() != 0
        || container.is_null()
        || c_api::trade_scope_open() != 0
        || c_api::stock_scope_slot() != 0
        || x4::os::thread_id() != c_api::ui_thread()
    {
        return false;
    }
    let cell = c_api::cell();
    let now = if cell.is_null() { Address::NULL } else { Address::new(cell.load_plain::<usize>()) };
    let owner = c_api::owner_of(container);
    if now.is_null() || owner.is_null() || owner == now || !pool_faction(owner) {
        return false;
    }
    for k in 2..=LAST_SLOT {
        if c_api::slot_faction(k) != owner {
            continue;
        }
        // Slot k's library in X4's player: asked while the player faction is still the simulation's.
        c_api::research_view_enter(k);
        c_api::set_sim_saved(Opaque::of_value(now.value()));
        cell.store_plain::<usize>(owner.value());
        c_api::set_sim_slot(k);
        STATE.sim_scopes.fetch_add(1, Ordering::SeqCst);
        return true;
    }
    false
}

/// The simulation's player faction and X4's player library back (fpres_sim_leave).
pub fn sim_leave() {
    if c_api::sim_slot() == 0 {
        return;
    }
    let cell = c_api::cell();
    let k = c_api::sim_slot();
    cell.store_plain::<usize>(c_api::sim_saved().value());
    c_api::set_sim_slot(0);
    c_api::set_sim_saved(Opaque::NULL);
    c_api::research_view_leave(k);
}
