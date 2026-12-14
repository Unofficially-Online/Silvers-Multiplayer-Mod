//! The replay of one cover or stance key (pilot_stock): every handler the id reaches, in pstk_replay_walk's
//! order; X4's player handler restated for the slot's player inside a crash guard.
use x4::guard::{self, Filter};
use x4::{Address, Ordering, data, image};

use super::c_api::{self, PLAYER_SLOTS};
use super::cover_read::{entry, singleton};
use super::keys_apply::{KEY_COVER, KEY_STANCE, cover_key, stance_key};
use super::state::STATE;
use super::types::LAST_KEY_BYTES;

/// A replayed id of this module: the keys ride the record while the module is installed (pcov_key_replayed).
pub fn key_replayed(kind: u32, id: i32) -> bool {
    c_api::installed() != 0 && kind == c_api::STOCK_ACTION && (id == KEY_COVER || id == KEY_STANCE)
}

/// The cover key's after-look for the look row: the ship's pilot (P the player, n another, 0 nobody), then
/// whether the ship and the player wear a cover.
fn note_last_key(slot: u32, player: Address) {
    let ship = c_api::x4_occupied_ship();
    if ship.is_null() || slot as usize > PLAYER_SLOTS {
        return;
    }
    let pilot = c_api::call_pilot(entry(ship, data::ship::slot::PILOT_VSLOT), ship);
    // Each byte written as it is read, as the C (a fault part way leaves the earlier bytes written).
    let k = slot as usize;
    let who = if pilot == player {
        b'P'
    } else if !pilot.is_null() {
        b'n'
    } else {
        b'0'
    };
    STATE.last_key.set_at2(k, 0, who);
    let ship_cover = ship.offset(data::object::COVER).load_plain::<Address>();
    STATE.last_key.set_at2(k, 1, if ship_cover.is_null() { b'n' } else { b'y' });
    let player_cover = player.offset(data::entity::COVER).load_plain::<Address>();
    STATE.last_key.set_at2(k, 2, if player_cover.is_null() { b'n' } else { b'y' });
    STATE.last_key.set_at2(k, LAST_KEY_BYTES - 1, 0);
}

/// X4's player handler for one key, restated (the body of C's __try).
fn handle_key(slot: u32, id: i32, player: Address) {
    if id == KEY_COVER {
        cover_key(slot, player);
        note_last_key(slot, player);
    } else {
        stance_key(slot);
    }
}

/// The replay of one key: other handlers through pilot_stock's call; X4's player handler restated for the
/// slot's player (the singleton in the slot's scope), a fault counted (pcov_key_walk).
pub fn key_walk(header: Address, kind: u32, id: i32, value: u32) {
    let (mut node, upper) = c_api::walk_first(header, id);
    let scope = c_api::scope_slot();
    let slot = if scope != 0 { scope } else { 1 };
    let player_handler = image::address(data::player::proposed::function::INPUT_ACTION_HANDLER.rva);
    while !node.is_null() && node != upper {
        let handler = c_api::node_handler(node);
        if handler != player_handler {
            c_api::stock_call(handler, kind, id, value);
            node = c_api::walk_next(node);
            continue;
        }
        let player = singleton();
        STATE.counts.keys[usize::from(id == KEY_STANCE)].fetch_add(1, Ordering::SeqCst);
        if slot as usize <= PLAYER_SLOTS {
            STATE.counts.key_slots[slot as usize].fetch_add(1, Ordering::SeqCst);
        }
        if player.is_null() {
            STATE.counts.none.fetch_add(1, Ordering::SeqCst);
            node = c_api::walk_next(node);
            continue;
        }
        if guard::catch(Filter::AccessViolation, || handle_key(slot, id, player)).is_err() {
            STATE.counts.faults.fetch_add(1, Ordering::SeqCst);
        }
        node = c_api::walk_next(node);
    }
}
