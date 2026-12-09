//! Foot slots: players 2..N get up, walk and sit down as player 1 does, the same on every PC. Each step runs in the
//! slot's own scope, where X4's player singleton is slot k's player with its walking bank swapped in; X4's walking
//! update is called for every walker; sit-downs take the ship's controls again, or seat at a dock, a post, another
//! own ship; the pilot chair plays. Turn on: native_gate_pilot_foot_slots (+ _pilot_chair, _pfslot_seed, _settle).
//! Kept C (c_kept.h): the pins' checks (X4EXPECT) and the two pslot_slot entry points' wrappers.
//! History: docs/native/history/pilot_foot_slots.md
mod bank_apply;
mod c_api;
mod chair_apply;
mod docks_resolve;
mod lua_export;
mod pass_apply;
mod placement_apply;
mod posts_apply;
mod questions_resolve;
mod receipt_compute;
mod reseat_apply;
mod seats_find;
mod ships_resolve;
mod sit_apply;
mod slots_arm;
mod stand_apply;
mod state;
mod status_write;
mod take_apply;
mod types;
mod update_apply;

use x4::{Address, CText};

use state::STATE;
use types::{FIRST_SLOT, LAST_SLOT};

/// Stop reason 185 (pilot_foot's) with this why, the first one kept; always false (pfslot_fail).
fn fail(why: CText) -> bool {
    let why = c_api::leave_named(why);
    STATE.stage.set(CText::of(c"failed"));
    if c_api::why().bytes().expect("pfslot_why") == b"-" {
        c_api::set_why(why);
    }
    STATE.failed.set(true);
    c_api::set_foot_failed();
    c_api::set_foot_why(c_api::why());
    false
}

/// `fail` on a literal reason.
fn fail_with(why: &'static core::ffi::CStr) -> bool {
    fail(CText::of(why))
}

/// As `fail`, and the native pass told at once (pfslot_async).
fn fail_async(why: CText) {
    let why = c_api::leave_named(why);
    fail(why);
    c_api::async_fail(why);
}

/// `fail_async` on a literal reason.
fn fail_async_with(why: &'static core::ffi::CStr) {
    fail_async(CText::of(why));
}

/// Armed (pfslot_armed, kept in C for the modules before this one).
fn armed() -> bool {
    c_api::armed() != 0
}

/// Slot k is one of the module's (2..N).
fn moves(k: u32) -> bool {
    (FIRST_SLOT..=LAST_SLOT).contains(&k)
}

/// pilot_native's image base (pnat_base: the image, or a test's stand-in region; null before arming).
fn base() -> Address {
    c_api::image_base()
}

/// The address of a 9.00 RVA at pilot_native's base (C's X4B(pnat_base, rva)).
fn at(rva: u32) -> Address {
    x4::image::address_in(base(), rva)
}

/// A pointer read where C reads 8 bytes with read_local; None when unreadable.
fn read_pointer(address: Address) -> Option<Address> {
    address.read::<usize>().map(Address::new)
}

/// A pointer read that must also be non-null (C's `read_local(p, &q, 8) && q`).
fn read_object(address: Address) -> Option<Address> {
    read_pointer(address).filter(|object| !object.is_null())
}
