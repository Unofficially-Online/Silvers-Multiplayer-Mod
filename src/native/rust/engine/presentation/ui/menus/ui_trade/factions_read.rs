//! A slot's faction (the owner of its ship now, the same on every client) and a faction's balance, read as X4's
//! GetPlayerMoney reads the player's: the faction's data, its account handle, the account, its balance getter.
use x4::{Address, data, image};

use super::c_api;
use super::types::{Balance, PLAYER_SLOTS};

/// Slot `slot`'s faction: the owner of its ship now; None without a ship (uitrade_slot_faction).
pub fn slot_faction(slot: u32) -> Option<Address> {
    if slot < 1 || slot > c_api::slot_count() || slot > PLAYER_SLOTS || c_api::slot_runtime(slot) == 0 {
        return None;
    }
    let ship = c_api::component_of(c_api::slot_runtime(slot));
    if ship.is_null() {
        return None;
    }
    Some(c_api::owner(ship)).filter(|owner| !owner.is_null())
}

/// `faction`'s balance in cents (uitrade_balance). X4's dummy account counts as none: its balance getter draws
/// from the thread's RNG, and a read must not.
pub fn balance(faction: Address) -> Balance {
    if faction.is_null() {
        return Balance::Unread;
    }
    let Some(faction_data) = faction.offset(data::faction::proposed::DATA).read::<usize>() else {
        return Balance::Unread;
    };
    if faction_data == 0 {
        return Balance::Unread;
    }
    let handle = Address::new(faction_data).offset(data::faction_data::proposed::ACCOUNT_HANDLE);
    let account = c_api::account_of(handle);
    if account.is_null() {
        return Balance::NoAccount;
    }
    let base = c_api::image_base();
    let dummy = image::address_in(base, data::account::global::NULL_ACCOUNT.rva).read::<usize>();
    if dummy == Some(account.value()) {
        return Balance::NoAccount;
    }
    let Some(vtable) = account.read::<usize>().filter(|&vtable| vtable != 0) else {
        return Balance::Unread;
    };
    let getter_at = Address::new(vtable).offset(data::account::proposed::slot::BALANCE.offset());
    let Some(getter) = getter_at.read::<usize>().filter(|&getter| getter != 0) else {
        return Balance::Unread;
    };
    let getter = Address::new(getter);
    if getter == image::address_in(base, data::dummy_account::proposed::function::BALANCE.rva) {
        return Balance::NoAccount;
    }
    Balance::Cents(c_api::call_balance(getter, account))
}
