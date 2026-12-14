//! A pool faction's own account, made as X4 makes a container's: SMem::Allocate, the AccountClass constructor (it
//! takes a slot of the account registry), its handle written into the faction's data. Every client makes it at
//! the same tick of the probe's frame, so the registry gives the same slot everywhere.
use x4::{data, os};

use super::c_api;
use super::factions_read::{balance, slot_faction};
use super::state::STATE;
use super::types::Balance;

/// Slot `slot`'s faction gets its own account when it has none: 1 made, 0 it has one, -1 refused (no faction or
/// its data, not the UI thread, a scope open) (uitrade_account_ensure).
pub fn account_ensure(slot: u32) -> i32 {
    if os::thread_id() != c_api::ui_thread() || STATE.scope.open.get() != 0 {
        return -1;
    }
    let Some(faction) = slot_faction(slot) else {
        return -1;
    };
    if let Balance::Cents(_) = balance(faction) {
        return 0;
    }
    let Some(faction_data) = faction.offset(data::faction::proposed::DATA).read::<usize>() else {
        return -1;
    };
    if faction_data == 0 {
        return -1;
    }
    let account = c_api::new_account();
    if account.is_null() {
        return -1;
    }
    let handle = account.offset(data::account::proposed::HANDLE).load_plain::<u64>();
    if handle == 0 {
        return -1;
    }
    x4::Address::new(faction_data).offset(data::faction_data::proposed::ACCOUNT_HANDLE).store_plain(handle);
    STATE.accounts_made.set(STATE.accounts_made.get() + 1);
    1
}
