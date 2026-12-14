//! Run a seated player's scan in that player's scope and forward the five shared posts before X4.
use x4::data::event_source;
use x4::{Address, image};

use super::c_api;
use super::entry_sites::SCAN;
use super::types::{PLAYER_SLOTS, SCAN_POSTS};

/// No nested scope, no first player and no unseated match.
pub fn slot(player: Address) -> u32 {
    if player.is_null() || c_api::scope_slot() != 0 {
        return 0;
    }
    (2..=PLAYER_SLOTS).find(|&k| c_api::seated(k) != 0 && c_api::slot_player(k) == player).unwrap_or(0)
}

/// A failed entry still runs X4's routine and counts as a plain scan.
pub fn run(player: Address, flag: u8) {
    let target = SCAN.target(c_api::scan_test());
    let native: extern "C" fn(Address, u8) = target.as_c_fn().expect("scan");
    let k = slot(player);
    if k == 0 {
        native(player, flag);
    } else if c_api::scope_enter(k) == 0 {
        c_api::scans_plain_add();
        native(player, flag);
    } else {
        c_api::scans_scoped_add();
        native(player, flag);
        c_api::scope_leave(k);
    }
}

/// Forward only the scoped player's own post, then pass the original event and flags through unchanged.
pub fn post(source: Address, event: Address, time: f64, immediate: u8) -> usize {
    let k = c_api::scope_slot();
    if (2..=PLAYER_SLOTS).contains(&k)
        && !source.is_null()
        && source == c_api::slot_player(k)
        && !event.is_null()
    {
        c_api::scan_posts_forwarded_add();
        c_api::scan_forward(k, event, time);
    }
    let entry = image::address_in(c_api::native_base(), event_source::function::POST_EVENT.rva);
    let send: extern "C" fn(Address, Address, f64, u8) -> usize = entry.as_c_fn().expect("scan post");
    send(source, event, time, immediate)
}

/// Count only successful restores, including during rollback.
fn remove(i: u32) {
    if c_api::scan_remove(i) != 0 {
        c_api::scan_count_down();
    }
}

/// On a failed installation, undo the prefix in reverse order.
pub fn install_posts() {
    if c_api::scan_posts_installed() != 0 || c_api::scan_installed() == 0 || c_api::scan_body_pinned() == 0 {
        return;
    }
    for i in 0..SCAN_POSTS {
        if c_api::scan_install_site(i) == 0 {
            for previous in (0..i).rev() {
                remove(previous);
            }
            return;
        }
        c_api::scan_count_up();
    }
}

/// Ordinary teardown walks forward until no posts remain.
pub fn restore_posts() {
    for i in 0..SCAN_POSTS {
        if c_api::scan_posts_installed() == 0 {
            break;
        }
        remove(i);
    }
}
