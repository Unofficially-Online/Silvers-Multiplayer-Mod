//! The pins: the music call and its eleven Player sites, Collectable::vfunc539 and its two calls, the macro
//! data, the player's ship and the sound start are the ones this module was written for; then X4's functions.
use x4::data::{collectable, r#macro, music_system, player, sound};

use super::c_api;

/// 1 when every pin holds, X4's functions then filled; the first failure names its RVA in pin_failed_rva
/// (C: laud_pins, its order).
pub fn pins() -> bool {
    let music = music_system::proposed::function::COMMAND.rva;
    if !c_api::music_pinned() {
        c_api::set_pin_failed_rva(music);
        return false;
    }
    for site in c_api::PLAYER_SITES {
        if !c_api::call_pinned(site, music) {
            c_api::set_pin_failed_rva(site);
            return false;
        }
    }
    let checks = [
        (c_api::collect_pinned as fn() -> bool, collectable::proposed::function::ON_TOUCH.rva),
        (c_api::space_data_pinned, r#macro::proposed::function::DATA.rva),
        (c_api::player_ship_pinned, player::proposed::function::CONTROLLED_OBJECT.rva),
        (c_api::sound_pinned, sound::proposed::function::START.rva),
    ];
    for (pinned, rva) in checks {
        if !pinned() {
            c_api::set_pin_failed_rva(rva);
            return false;
        }
    }
    if !c_api::sites_in_blocks() || c_api::alert_pins() == 0 {
        return false;
    }
    c_api::functions_fill();
    true
}
