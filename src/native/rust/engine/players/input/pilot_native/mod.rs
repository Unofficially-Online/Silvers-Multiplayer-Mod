//! Pilot native, part 1: the gate's hooks in X4's input path, installed inert at start-2 and switched on together,
//! checked every live pass, removed at stop+1; one pass runs the schedule of every slot module, and the restore
//! chain puts back the X4 code those modules patched. The routers, the entry patches' table, the dispatchers, the
//! arming and the module state stay C (kept C parts; part 2 of the port moves them).
//! SIMULATION-AFFECTING: the pass schedule decides when every slot module runs and when a session stops.
//! History: docs/native/history/pilot_native.md
mod c_api;
mod changed_write;
mod lua_export;
mod modules_restore;
mod pass_apply;
mod pieces_install;
mod pieces_verify;
mod state;
mod status_write;
mod types;

use x4::c::is;
use x4::{Address, CText, image};

use types::MODE_STOCK;

/// Stock mode is the module's mode now (C's `pnat_mode == PNAT_MODE_STOCK`, read where C reads it).
fn stock() -> bool {
    c_api::mode() == MODE_STOCK
}

/// A byte global of X4 read in place (C's `*PNAT_U8(rva)`), relative to pnat_base.
fn load_byte(global: &x4::facts::Global) -> u8 {
    image::load_value_in::<u8>(c_api::base(), global)
}

/// X4's input object (C's `read_local(X4B(pnat_base, PNAT_INPUT), &input, 8)`); None when unreadable.
fn read_input() -> Option<Address> {
    image::address_in(c_api::base(), types::INPUT.rva).read::<usize>().map(Address::new)
}

/// The controller's ship (C's `read_local(controller + 0x28, &ship, 8)`); None when unreadable.
fn read_ship(controller: Address) -> Option<Address> {
    controller.offset(types::CONTROLLED.offset).read::<usize>().map(Address::new)
}

/// Fails the pass: the stage names the failure (pnat_fail); always false.
fn fail(stage: CText) -> bool {
    c_api::set_stage(stage);
    c_api::set_pilot_stage(stage);
    c_api::set_failed();
    c_api::set_replay_phase(0);
    false
}

/// A neighbour's int flag (C's `if (x)`).
fn on(value: i32) -> bool {
    is(value)
}
