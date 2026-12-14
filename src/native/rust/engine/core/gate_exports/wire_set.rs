//! Initial wire configuration and the same-value checks on UI reload.
use crate::core::net::wire::{CLIENTS_MAX, LOOKAHEAD_MAX};

use super::c_api;

/// Select the protocol and client count, clearing both window modes when returning to protocol 2.
pub fn configure(version: u32, clients: u32) -> bool {
    let valid = match version {
        2 => clients == 2,
        3 => (2..=CLIENTS_MAX).contains(&clients),
        _ => false,
    };
    if c_api::used() != 0 {
        return valid && version == c_api::version() && clients == c_api::clients();
    }
    if !valid {
        return false;
    }
    if version != 3 {
        c_api::set_window(0);
        c_api::clear_adaptive();
    }
    c_api::set_version(version);
    c_api::set_clients(clients);
    true
}

/// Select a fixed lookahead window on protocol 3, or confirm the one already in use.
pub fn lookahead(ticks: u32) -> bool {
    let valid = c_api::version() == 3 && ticks <= LOOKAHEAD_MAX;
    if c_api::used() != 0 && c_api::adaptive() != 0 {
        return false;
    }
    if valid && c_api::used() == 0 {
        c_api::clear_adaptive();
    }
    if c_api::used() != 0 {
        return valid && ticks == c_api::window();
    }
    if !valid {
        return false;
    }
    c_api::set_window(ticks);
    true
}
