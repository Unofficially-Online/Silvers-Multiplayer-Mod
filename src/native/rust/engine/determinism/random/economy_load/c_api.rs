//! What the C unit sees of economy load while C code still reads it (tools/dev/rust_shell.py). The page, its stub,
//! the site's state, the pins and the displacement swap stay C (c_kept.h).
use x4::Address;
use x4::Row;
use x4::c::{Opaque, Volatile, c_char, c_int};
use x4::data::{container, random};

use super::state::STATE;
use super::types::{DOMAIN, STUB, ScheduleFn, UNMAPPED};
use super::{lua_export, schedule_keyed, session_arm, site_check, status_write};

/// X4's schedule of a container's next economy run (container.schedule_economy).
pub fn x4_schedule() -> ScheduleFn {
    container::proposed::function::SCHEDULE_ECONOMY.as_c_fn::<ScheduleFn>()
}

/// A container's saved ID by its runtime ID, 0 when none (determinism/creation/world_identity.h).
pub fn world_identity_lookup(runtime: u64) -> u64 {
    world_identity_lookup_c(runtime)
}

/// The world identity map exists (C's `world_identities` non-NULL: an arming need).
pub fn world_identities() -> bool {
    world_identities_c() != 0
}

/// The script RNG steps from one word to another, u32::MAX when not found (determinism/random/rng_steps.h).
pub fn script_rng_steps(from: u64, to: u64) -> u32 {
    script_rng_steps_c(from, to)
}

/// The pins of the call window, the schedule and FloatRange (kept C's eco_pins).
pub fn pins() -> bool {
    pins_c() != 0
}

/// The site: 0 X4's schedule, 1 our page, -1 anything else (kept C's eco_state).
pub fn site_state() -> i32 {
    site_state_c()
}

/// The page holds our stub (kept C's eco_stub_ok).
pub fn stub_ok() -> bool {
    stub_ok_c() != 0
}

/// A page within the call's reach; NULL when none (kept C's eco_alloc_page).
pub fn alloc_page() -> Address {
    alloc_page_c()
}

/// The stub written into the page, executable and flushed; false when a protection change failed.
pub fn page_write() -> bool {
    page_write_c() != 0
}

/// The site's displacement to our page (`ours`) or back to X4's schedule, by compare-and-swap (kept C's eco_cas
/// of eco_rel, as eco_arm and eco_restore write it).
pub fn swap(ours: bool) -> bool {
    swap_c(x4::c::flag(ours)) != 0
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// Build a status row into `out` (cleared first) and pass its answer through C's srow_done, as the Lua method does.
pub fn status_done(out: &mut [u8], build: impl FnOnce(&mut Row<'_>) -> c_int) -> c_int {
    out[0] = 0;
    let answer = {
        let mut row = Row::begin(out);
        build(&mut row)
    };
    srow_done_c(out.as_mut_ptr().cast::<c_char>(), out.len(), answer)
}

x4::c_api! {
    module "determinism/random/economy_load" prefix x4eco;
    state {
        eco_installed: c_int = STATE.installed;
        eco_restored: c_int = STATE.restored;
        eco_page: Address = STATE.page;
        eco_calls: Volatile<i64> = STATE.calls;
        eco_keyed: Volatile<i64> = STATE.keyed;
        eco_unmapped: Volatile<i64> = STATE.unmapped;
        eco_threads: Volatile<i64> = STATE.threads;
        eco_failures: Volatile<i64> = STATE.failures;
        eco_draws: u64 = STATE.draws;
        eco_keyset: u64 = STATE.keyset;
        eco_nextset: u64 = STATE.nextset;
        eco_stage: *const c_char = STATE.stage;
        eco_native: Option<extern "C" fn(Opaque, f64)> = STATE.native;
        eco_word_fn: Option<extern "C" fn() -> *mut u64> = STATE.word_fn;
    }
    functions {
        fn eco_entry(container: Opaque, last: f64) = schedule_keyed::entry(container, last);
        fn eco_arm() -> c_int = x4::c::flag(session_arm::arm());
        fn eco_owned() -> c_int = x4::c::flag(site_check::owned());
        fn eco_check() -> c_int = x4::c::flag(site_check::check());
        fn eco_restore() = site_check::restore();
        fn eco_status(out: *mut c_char, cap: usize) -> c_int = x4::c::row(out, cap, status_write::status_write);
    }
    lua {
        lua_economy_load_rng = lua_export::economy_load_rng;
        lua_economy_load_rng_status = lua_export::economy_load_rng_status;
    }
    imports {
        fn world_identity_lookup_c(runtime: u64) -> u64 = "world_identity_lookup(runtime)";
        fn world_identities_c() -> c_int = "world_identities != NULL";
        fn script_rng_steps_c(from: u64, to: u64) -> u32 = "script_rng_steps(from, to)";
        fn pins_c() -> c_int = "eco_pins()";
        fn site_state_c() -> c_int = "eco_state()";
        fn stub_ok_c() -> c_int = "eco_stub_ok()";
        fn alloc_page_c() -> Address = "eco_alloc_page()";
        fn page_write_c() -> c_int = "eco_page_write()";
        fn swap_c(ours: c_int) -> c_int =
            "ours ? eco_cas(eco_rel(X4P(ECO_SCHEDULE)), eco_rel(eco_page)) : eco_cas(eco_rel(eco_page), eco_rel(X4P(ECO_SCHEDULE)))";
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn srow_done_c(out: *mut c_char, capacity: usize, answer: c_int) -> c_int =
            "srow_done(\"economy_load_rng_status\", out, capacity, answer)";
    }
    constants {
        ECO_DOMAIN = DOMAIN;
        ECO_UNMAPPED = UNMAPPED;
        ECO_STUB = STUB;
        ECO_SITE = container::proposed::site::IMPORT_SCHEDULE_ECONOMY_CALL_3F0D95.rva;
        ECO_SCHEDULE = container::proposed::function::SCHEDULE_ECONOMY.rva;
        ECO_SCHEDULE_SIZE = container::proposed::function::SCHEDULE_ECONOMY.size;
        ECO_FLOAT_RANGE = random::function::FLOAT_RANGE.rva;
    }
    c_includes {
        "determinism/random/economy_load/c_kept.h";
    }
}
