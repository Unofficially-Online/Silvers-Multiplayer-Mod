//! The running module's state, read through the game client (leave_state).
use x4::data::{game_client, game_module};
use x4::{Address, image};

use super::quit_verify;

/// The running module's state; 0 when the code is not the pinned one or any read fails (leave_state).
pub fn state() -> u32 {
    if !quit_verify::pinned() {
        return 0;
    }
    let Some(client) = image::address(game_client::global::INSTANCE.rva).read::<Address>() else {
        return 0;
    };
    if client.is_null() {
        return 0;
    }
    let Some(module) = client.offset(game_client::MODULE).read::<Address>() else {
        return 0;
    };
    if module.is_null() {
        return 0;
    }
    module.offset(game_module::proposed::STATE).read::<u32>().unwrap_or(0)
}
