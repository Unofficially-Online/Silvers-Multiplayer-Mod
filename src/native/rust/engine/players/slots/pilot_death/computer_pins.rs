//! The ship computer's pins: the autopilot's engaged and disengaged posts, the player's speaker, and for the
//! player's own signals the hazard and atmosphere posts, their names and the hazard's click. X4's numbers are
//! still C's (pilot_death/c_kept_computer.h), read by name.
use x4::data::player::proposed::{ATMOSPHERE_SIGNAL_NAME_LEA, HAZARD_SIGNAL_NAME_LEA};
use x4::mem::{hash_ok_c, image_slice};
use x4::{Address, CText, image};

use super::c_api;

/// `call rel32` (an x86 opcode, not an X4 number).
const CALL: u8 = 0xe8;
/// The bytes of `call rel32` (x86).
const CALL_BYTES: u32 = 5;
/// `lea rax, [rip + disp32]`: its three opcode bytes (x86).
const LEA_RAX: [u8; 3] = [0x48, 0x8d, 0x05];
/// The bytes of such a `lea` (x86).
const LEA_BYTES: u32 = 7;
/// The hazard signal's name in X4's data, with its terminating zero.
const HAZARD_NAME: &[u8] = b"entering_hazardous_region\0";
/// The atmosphere signal's name, with its terminating zero.
const ATMOSPHERE_NAME: &[u8] = b"entering_atmosphere\0";

/// The autopilot's two posts and the player's speaker hash as pinned (C's pvehk_computer_pins).
pub fn pins() -> bool {
    holds(c_api::engaged_pin(), c_api::engaged_pin_size(), c_api::engaged_sha())
        && holds(c_api::disengaged_pin(), c_api::disengaged_pin_size(), c_api::disengaged_sha())
        && holds(c_api::speaker_pin(), c_api::speaker_pin_size(), c_api::speaker_sha())
}

/// The player's own signals (C's pvehk_computer_player_pins), checked in C's order.
pub fn player_pins() -> bool {
    c_api::hazard_block_ok() != 0
        && hazard_post_pinned()
        && byte_at(c_api::hazard_click_site()) == CALL
        && call_target(c_api::hazard_click_site()) == c_api::hazard_sound()
        && holds(c_api::hazard_sound(), c_api::hazard_sound_size(), c_api::hazard_sound_sha())
        && bytes_at(c_api::hazard_name(), HAZARD_NAME)
        && holds(c_api::atmosphere_pin(), c_api::atmosphere_pin_size(), c_api::atmosphere_sha())
        && byte_at(c_api::atmosphere_site()) == CALL
        && call_target(c_api::atmosphere_site()) == c_api::post_now()
        && lea_target(ATMOSPHERE_SIGNAL_NAME_LEA) == c_api::atmosphere_name()
        && bytes_at(c_api::atmosphere_name(), ATMOSPHERE_NAME)
}

/// The hazard's post at its resume address and the `lea` of its name.
fn hazard_post_pinned() -> bool {
    let resume = c_api::hazard_resume();
    byte_at(resume) == CALL
        && call_target(resume) == c_api::post_now()
        && bytes_at(HAZARD_SIGNAL_NAME_LEA, &LEA_RAX)
        && lea_target(HAZARD_SIGNAL_NAME_LEA) == c_api::hazard_name()
}

/// The image's bytes at `rva` hash as pinned.
fn holds(rva: u32, size: u32, sha: CText) -> bool {
    hash_ok_c(image_slice(image::p(rva), size as usize), sha.as_ptr())
}

/// The image's byte at `rva` (C's X4P(rva)[0]).
fn byte_at(rva: u32) -> u8 {
    Address::new(image::p(rva) as usize).load_plain::<u8>()
}

/// The image holds `expected` at `rva` (C's memcmp).
fn bytes_at(rva: u32, expected: &[u8]) -> bool {
    image_slice(image::p(rva), expected.len()) == expected
}

/// The 9.00 RVA the `call rel32` at `site` calls (C's pvehk_call_target).
fn call_target(site: u32) -> u32 {
    let rel = Address::new(image::p(site) as usize).offset(1).load_plain::<i32>();
    image::rel(site + CALL_BYTES, rel)
}

/// The 9.00 RVA the `lea r, [rip + disp32]` at `site` names (C's pvehk_lea_target).
fn lea_target(site: u32) -> u32 {
    let rel = Address::new(image::p(site) as usize).offset(3).load_plain::<i32>();
    image::rel(site + LEA_BYTES, rel)
}
