//! The owner's screen: the dialog listener's slot and the menu interface's slot to our functions (kept C in
//! c_kept_screen.h: they read the conversation of now), and back at the stop. The menu slot is found at run time;
//! when it is not there the dialog alone is armed (menu_absent in the row).
use x4::Address;
use x4::hook::Code;

use super::c_api;
use super::state::STATE;
use super::types::{DialogFn, MenuFn};

/// The address X4's dialog start is called at, 0 none (C's `(void *)cvo_dialog_original`).
fn dialog_address(function: Option<DialogFn>) -> Address {
    function.map_or(Address::new(0), |function| Code::of(function).address())
}

/// The address X4's menu open is called at, 0 none (C's `(void *)cvo_menu_original`).
fn menu_address(function: Option<MenuFn>) -> Address {
    function.map_or(Address::new(0), |function| Code::of(function).address())
}

/// The dialog slot to our listener, then the menu slot when it is found (cvo_screen_install; false only when
/// the dialog's swap fails).
pub fn install() -> bool {
    let dialog = c_api::dialog_entry();
    STATE.dialog_original.set(c_api::entry_word(dialog).as_c_fn::<DialogFn>());
    if !c_api::entry_swap(dialog, dialog_address(STATE.dialog_original.get()), c_api::dialog_hook()) {
        return false;
    }
    STATE.dialog_installed.set(1);
    let menu = c_api::menu_slot_find();
    if !menu.is_null() {
        STATE.menu_original.set(c_api::entry_word(menu).as_c_fn::<MenuFn>());
        if c_api::entry_swap(menu, menu_address(STATE.menu_original.get()), c_api::menu_hook()) {
            STATE.menu_slot_at.set(menu);
            STATE.menu_installed.set(1);
        }
    }
    true
}

/// The menu slot, then the dialog slot, back to X4's (cvo_screen_restore; a slot no longer ours stays
/// installed).
pub fn restore() {
    if STATE.menu_installed.get() != 0
        && c_api::entry_swap(
            STATE.menu_slot_at.get(),
            c_api::menu_hook(),
            menu_address(STATE.menu_original.get()),
        )
    {
        STATE.menu_installed.set(0);
    }
    if STATE.dialog_installed.get() != 0
        && c_api::entry_swap(
            c_api::dialog_entry(),
            c_api::dialog_hook(),
            dialog_address(STATE.dialog_original.get()),
        )
    {
        STATE.dialog_installed.set(0);
    }
}

/// Both installed slots still hold our functions (cvo_screen_intact).
pub fn intact() -> bool {
    (STATE.dialog_installed.get() == 0 || c_api::entry_word(c_api::dialog_entry()) == c_api::dialog_hook())
        && (STATE.menu_installed.get() == 0
            || c_api::entry_word(STATE.menu_slot_at.get()) == c_api::menu_hook())
}
