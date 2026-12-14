//! What the C unit sees of ship while C code still reads it (tools/dev/rust_shell.py), and the calls into the C
//! neighbours (registry, actor_all, core/seed.h). The vtable entry's compare-and-swap and X4's Move pin stay C.
use core::ffi::c_void;

use x4::c::{Opaque, Volatile, Word, c_char, c_int, c_uint};
use x4::data::{ship, ship_extra_large, ship_large, ship_medium, ship_small};
use x4::{Address, Row};

use super::state::STATE;
use super::types::{ACTOR_CAPACITY, MoveFn, SampleCells};
use super::{lua_export, moves_apply, slots_install, status_write};

/// The address X4 calls through the small and extra-large entries: the C shell's `ship_move` (gate.c compares the
/// entry with `(void *)ship_move`, so it is that one address in every use).
pub fn move_hook() -> Address {
    move_hook_c()
}

/// The address X4 calls through the medium and large entries: the C shell's `ship_ml_move`.
pub fn ml_move_hook() -> Address {
    ml_move_hook_c()
}

/// The vtable entry at 9.00 RVA `entry` from `expected` to `value` (kept C's ship_swap_at).
pub fn swap_at(entry: u32, expected: Address, value: Address) -> bool {
    swap_at_c(entry, expected, value) != 0
}

/// X4's Move holds the pinned bytes (C's hash_ok in ship_install: 1503 bytes).
pub fn move_pinned() -> bool {
    move_pinned_c() != 0
}

/// The component in actor slot `slot` (0-based), NULL when empty (registry's actor_components).
pub fn actor_component(slot: u32) -> Address {
    actor_component_c(slot)
}

/// The runtime ID actor slot `slot` (0-based) was filled with (registry's actor_ids).
pub fn actor_id(slot: u32) -> u64 {
    actor_id_c(slot)
}

/// The registry sees a ship (registry_observe_object, the SHIP kind).
pub fn registry_observe_ship(this: Opaque) {
    registry_observe_ship_c(this);
}

/// actor_all keys the other ships' Moves.
pub fn actor_all_on() -> bool {
    actor_all_on_c() != 0
}

/// actor_all runs `original` for ship `this` on its keyed word (the thread's word as actor_all gives it).
pub fn actor_all_ship_execute(original: MoveFn, this: Opaque) {
    actor_all_ship_execute_c(Some(original), this);
}

/// Nested ships continue this stream (actor_all's ship depth up).
pub fn ship_depth_enter() {
    ship_depth_enter_c();
}

/// actor_all's ship depth down.
pub fn ship_depth_leave() {
    ship_depth_leave_c();
}

/// The session seed of one fixture Move (core/seed.h's actor_seed with stream 0 and detail 0).
pub fn actor_seed(domain: u64, tick: u64, actor: u32, calls: u64) -> u64 {
    actor_seed_c(domain, tick, actor, calls)
}

/// A Lua number names a ship's actor slot (registry).
pub fn actor_number_is_ship(actor: f64) -> bool {
    actor_number_is_ship_c(actor) != 0
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// The status row into `out` (cleared first; built only when `ui`) passed through C's srow_done, as the Lua method
/// does.
pub fn status_done(out: &mut [u8], ui: bool, build: impl FnOnce(&mut Row<'_>) -> c_int) -> c_int {
    out[0] = 0;
    let answer = if ui {
        let mut row = Row::begin(out);
        build(&mut row)
    } else {
        0
    };
    srow_done_c(out.as_mut_ptr().cast::<c_char>(), out.len(), answer)
}

/// C's ship_execute with a test's Move, sample and word.
fn execute_c(original: Option<MoveFn>, sample: *mut SampleCells, actor: c_uint, rng: *mut u64, this: Opaque) {
    let sample = x4::c::refer(sample.cast_const()).expect("ship_execute: sample");
    moves_apply::execute(original.expect("ship_execute: original"), sample, actor, Word::from_c(rng), this);
}

x4::c_api! {
    module "determinism/random/ship" prefix x4ship;
    state {
        ship_samples: [SampleCells; ACTOR_CAPACITY] = STATE.samples;
        ship_installed: c_int = STATE.installed;
        ship_restored: c_int = STATE.restored;
        ship_seeded: c_int = STATE.seeded;
        ship_owned_slots: c_uint = STATE.owned_slots;
        ship_calls: u64 = STATE.calls;
        ship_failures: u64 = STATE.failures;
        ship_ml_installed: c_int = STATE.ml_installed;
        ship_ml_slots: c_uint = STATE.ml_slots;
        ship_ml_calls: Volatile<i64> = STATE.ml_calls;
        ship_ml_keyed: Volatile<i64> = STATE.ml_keyed;
        ship_ml_fixture: Volatile<i64> = STATE.ml_fixture;
        ship_ml_native: Volatile<i64> = STATE.ml_native;
        ship_ml_original_test: Option<extern "C" fn(Opaque)> = STATE.ml_original_test;
        ship_ml_scope_test: Option<extern "C" fn(Option<extern "C" fn(Opaque)>, Opaque)> = STATE.ml_scope_test;
    }
    functions {
        fn ship_move(this: Opaque) = moves_apply::move_apply(this);
        fn ship_ml_move(this: Opaque) = moves_apply::ml_move_apply(this);
        fn ship_execute(original: Option<extern "C" fn(Opaque)>, s: *mut SampleCells, actor: c_uint, rng: *mut u64,
            this: Opaque) = execute_c(original, s, actor, rng, this);
        fn ship_swap(expected: *mut c_void, value: *mut c_void) -> c_int =
            x4::c::flag(slots_install::small_swap(Address::new(expected as usize), Address::new(value as usize)));
        fn ship_install_slots() -> c_int = x4::c::flag(slots_install::install_slots());
        fn ship_install(seed: c_int) -> c_int = x4::c::flag(slots_install::install(seed));
        fn ship_restore() = slots_install::restore();
        fn ship_ml_restore() = slots_install::ml_restore();
        fn ship_ml_owned() -> c_int = x4::c::flag(slots_install::ml_owned());
        fn ship_ml_arm() -> c_int = x4::c::flag(slots_install::ml_arm());
        fn ship_ml_status(out: *mut c_char, capacity: usize) -> c_int =
            x4::c::row(out, capacity, status_write::ml_status_write);
    }
    lua {
        lua_ship = lua_export::ship;
        lua_actor_rng_ml = lua_export::actor_rng_ml;
        lua_actor_rng_ml_status = lua_export::actor_rng_ml_status;
    }
    imports {
        fn move_hook_c() -> Address = "(unsigned char *)(void *)ship_move";
        fn ml_move_hook_c() -> Address = "(unsigned char *)(void *)ship_ml_move";
        fn swap_at_c(entry: c_uint, expected: Address, value: Address) -> c_int =
            "ship_swap_at(entry, expected, value)";
        fn move_pinned_c() -> c_int =
            "hash_ok(X4P(SHIP_MOVE), 1503, \"a0346a6203409b640354b5bef3df9521b06d53da40fd23a1c701e562a863ec8b\")";
        fn actor_component_c(slot: c_uint) -> Address = "actor_components[slot]";
        fn actor_id_c(slot: c_uint) -> u64 = "actor_ids[slot]";
        fn registry_observe_ship_c(this: Opaque) = "registry_observe_object(this, REGISTRY_SHIP)";
        fn actor_all_on_c() -> c_int = "actor_all_on()";
        fn actor_all_ship_execute_c(original: Option<extern "C" fn(Opaque)>, this: Opaque) =
            "actor_all_ship_execute(original, this, actor_all_tls_rng())";
        fn ship_depth_enter_c() = "++actor_all_ship_depth";
        fn ship_depth_leave_c() = "--actor_all_ship_depth";
        fn actor_seed_c(domain: u64, tick: u64, actor: c_uint, calls: u64) -> u64 =
            "actor_seed(domain, tick, actor, 0, calls, 0)";
        fn actor_number_is_ship_c(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn srow_done_c(out: *mut c_char, capacity: usize, answer: c_int) -> c_int =
            "srow_done(\"actor_rng_ml_status\", out, capacity, answer)";
    }
    constants {
        SHIP_ENTRY = ship_small::proposed::site::VTABLE_MOVE_SLOT.rva;
        SHIP_XL_ENTRY = ship_extra_large::proposed::site::VTABLE_MOVE_SLOT.rva;
        SHIP_M_ENTRY = ship_medium::proposed::site::VTABLE_MOVE_SLOT.rva;
        SHIP_L_ENTRY = ship_large::proposed::site::VTABLE_MOVE_SLOT.rva;
        SHIP_MOVE = ship::function::MOVE.rva;
        ACTOR_CAPACITY = ACTOR_CAPACITY;
    }
    layouts {
        type ship_sample = SampleCells { tick: tick, calls: calls, rng_before: rng_before, rng_after: rng_after };
    }
    c_includes {
        "determinism/random/ship/c_kept.h";
    }
}
