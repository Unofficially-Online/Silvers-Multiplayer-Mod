//! X4's Exit to main menu code is the one whose offsets the module reads (leave_pinned).
use x4::data::{game_client, quit_module_action};
use x4::image;

use super::state::STATE;
use super::types::{LOAD_BYTES, LOAD_HEAD, SHAPE};

/// QuitModuleAction's code reads the game client and writes module state 2 as expected; looked at once
/// (leave_pinned).
pub fn pinned() -> bool {
    if STATE.pin.get() == 0 {
        STATE.pin.set(-1);
        let quit = quit_module_action::proposed::rva::EXECUTE;
        let mut now = [0u8; LOAD_BYTES + SHAPE.len()];
        if image::address(quit).read_into(&mut now) && now[..3] == LOAD_HEAD && now[LOAD_BYTES..] == SHAPE {
            let d = i32::from_le_bytes([now[3], now[4], now[5], now[6]]);
            // C's X4D(LEAVE_CLIENT, LEAVE_QUIT_MODULE + 7u): the displacement in the running build
            let client = image::rva(game_client::global::INSTANCE.rva) as i64;
            let end = image::rva(quit + LOAD_BYTES as u32) as i64;
            if d == (client - end) as i32 {
                STATE.pin.set(1);
            }
        }
    }
    STATE.pin.get() > 0
}
