//! The game over guard, and the install and restore of every site of the module (C's pdeath_game_over,
//! pdeath_guard_install, pdeath_restore). X4's game over call in U::Player::vfunc9 is re-pointed to the guard
//! through a stub on the slots' near page: its player died another way (stop 163). The sites' own installs
//! are the kept parts' (C).
use x4::CText;

use super::c_api;
use super::pins_verify::fail;

/// X4's game over call, re-pointed here: counted, the module failed, the session stopped from any thread.
pub fn game_over() {
    c_api::game_overs_add();
    fail(CText::of(c"player_killed"));
    c_api::async_fail(CText::of(c"player_killed"));
}

/// The pass's first call: the guard, then every site of the module where this image has it, in C's order.
pub fn install() -> bool {
    if c_api::guard_installed() != 0 {
        return true;
    }
    if c_api::page().is_null() && c_api::page_alloc().is_null() {
        return false;
    }
    if c_api::guard_site_install() == 0 {
        return false;
    }
    c_api::poll_pins(); // before the entry's call site is re-pointed
    c_api::events_pins(); // MD's object and room events for a slot's player
    c_api::deliver_scope_set(1); // ...and its due events in its scope
    c_api::enter_install(); // X4's entry of a suited player
    c_api::fade_install(); // the fade of an exit or an entry
    c_api::menu_install(); // the menu of a seat change
    c_api::zone_install(); // a flying slot's reference frame
    c_api::did_install(); // what a slot's ship did
    c_api::collect_install(); // what a slot's ship picks up
    c_api::scan_install(); // a slot's player's scan and unlock progress
    c_api::scan_posts_install(); // ...and its posts
    super::scan_view::install(); // ...and its screen test in a slot's own view (after the posts: the body's pin)
    c_api::computer_install(); // a slot's ship computer's signals (after the UI replay's pins)
    c_api::guard_installed_set(1);
    true
}

/// At the stop: every site back, in the reverse order of the install; the guard's call last.
pub fn restore() {
    c_api::deliver_scope_set(0);
    c_api::due_restore();
    c_api::place_restore();
    c_api::now_restore();
    c_api::objcond_restore();
    c_api::computer_restore();
    super::scan_view::restore();
    c_api::scan_posts_restore();
    c_api::scan_restore();
    c_api::did_restore();
    c_api::collect_restore();
    c_api::zone_restore();
    c_api::menu_restore();
    c_api::fade_restore();
    c_api::enter_restore();
    if c_api::guard_installed() != 0 && c_api::guard_site_uninstall() != 0 {
        c_api::guard_installed_set(0);
    }
}
