//! What the C unit sees of contact orient while C code still reads it (tools/dev/rust_shell.py): the state
//! core/gate.c and the tests read and write, the functions they call, the order's helper X4 calls through the five
//! stubs, the Lua methods, and the C this module asks for (gate.c's frame state, island_order's owner keys,
//! world_created's identities switch, view_points' compare-and-swap).
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::Address;
use x4::c::{Volatile, flag, refer, row, slice_mut};
use x4::hook::Code;
use x4::patch::{CodePage, CodeWriter};

use super::hook_arm::arm;
use super::hook_restore::restore;
use super::lua_export;
use super::order_compute::carry;
use super::site_verify::{check, owned, pins_ok, state_of};
use super::state::STATE;
use super::status_write::write_status;
use super::stub_write::write_stub;
use super::types::{OBSERVE, OFF, ON, PAGE, REVERSE, SITES, STOP_REASON, STUB, Site};

/// The order's helper as the stubs call it (C's corient_cf): x, y, the place's index; the carry.
pub type CarryFn = extern "C" fn(*const u8, *const u8, c_uint) -> c_int;

/// The helper's address the stubs call (C's `(void *)corient_cf`).
pub fn helper_address() -> usize {
    Code::of::<CarryFn>(c_functions::corient_cf).address().value()
}

/// A fresh page of `size` bytes near `anchor` that `accept` takes; NULL when none (C's corient_alloc_page).
pub fn alloc_page_near(anchor: Address, size: usize, accept: fn(Address) -> bool) -> Address {
    Address::new(
        x4::patch::alloc_near(anchor.as_c(), size, |page| accept(Address::new(page as usize))) as usize
    )
}

/// One write session over the stub page (the core's: protect, write, protect back, flush).
pub fn write_page(page: Address, body: impl FnOnce(&mut CodeWriter<PAGE>) -> bool) -> bool {
    CodePage::<PAGE>::from_c(page.as_c()).is_some_and(|page| page.write(body))
}

/// `expected` at a 9.00 RVA swapped for `value` by view_points' compare-and-swap; whether it was there.
pub fn swap_bytes(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    view_cas_bytes(rva, expected.as_ptr(), value.as_ptr(), expected.len() as c_uint) != 0
}

/// An address C passed.
fn at(pointer: *const c_void) -> Address {
    Address::new(pointer as usize)
}

/// The test-facing stub writer: place `site` into C's `stub` (CORIENT_STUB bytes), run at `run`.
fn write_stub_c(
    stub: *mut u8,
    run: *mut u8,
    site: &Site,
    index: u32,
    base: *mut u8,
    helper: *mut c_void,
) -> usize {
    let out: &mut [u8; STUB] = slice_mut(stub, STUB).try_into().expect("corient_write_stub stub");
    write_stub(out, at(run.cast()), site, index, at(base.cast()), helper as usize)
}

x4::c_api! {
    module "determinism/physics/contact_orient" prefix x4corient;
    state {
        corient_page: *mut u8 = STATE.page;
        corient_mode: c_int = STATE.mode;
        corient_installed: c_int = STATE.installed;
        corient_restored: c_int = STATE.restored;
        corient_done: c_uint = STATE.done;
        corient_stage: *const c_char = STATE.stage;
        corient_failures: Volatile<i64> = STATE.failures;
        corient_calls: [Volatile<i64>; 5] = STATE.calls;
        corient_flips: [Volatile<i64>; 5] = STATE.flips;
        corient_unkeyed: Volatile<i64> = STATE.unkeyed;
        corient_bodyid: Volatile<i64> = STATE.bodyid;
        corient_agree: Volatile<i64> = STATE.agree;
        corient_last_owner: Volatile<i64> = STATE.last_owner;
        corient_last_vtable: Volatile<i64> = STATE.last_vtable;
        corient_sites: [Site; 5] = STATE.sites;
    }
    functions {
        #[hook] fn corient_cf(x: *const u8, y: *const u8, site: c_uint) -> c_int =
            flag(carry(at(x.cast()), at(y.cast()), site));
        fn corient_write_stub(stub: *mut u8, run: *mut u8, s: *const Site, index: c_uint, base: *mut u8, helper: *mut c_void) -> usize =
            write_stub_c(stub, run, refer(s).expect("corient_write_stub site"), index, base, helper);
        fn corient_state_of(i: c_uint) -> c_int = state_of(i as usize);
        fn corient_pins() -> c_int = flag(pins_ok());
        fn corient_arm(mode: c_int) -> c_int = flag(arm(mode));
        fn corient_owned() -> c_int = flag(owned());
        fn corient_check() -> c_int = flag(check());
        fn corient_restore() = restore();
        fn corient_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, write_status);
    }
    lua {
        lua_contact_orient = lua_export::contact_orient;
        lua_contact_orient_status = lua_export::contact_orient_status;
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn ui_thread() -> u32 = "ui_thread";
        fn boot_phase() -> c_int = "boot_phase";
        fn boot_mode() -> c_int = "boot_mode";
        fn accept_ui() -> c_int = "accept_ui()";
        fn identities_installed() -> c_int = "world_identity_installed";
        fn owner_key(runtime: u64) -> u64 = "iorder_owner_key(runtime)";
        fn view_cas_bytes(rva: c_uint, expected: *const u8, value: *const u8, n: c_uint) -> c_int = "view_cas_bytes(rva, expected, value, n)";
    }
    constants {
        CORIENT_SITES = SITES;
        CORIENT_STUB = STUB;
        CORIENT_PAGE = PAGE;
        CORIENT_STOP_REASON = STOP_REASON;
        CORIENT_OFF = OFF;
        CORIENT_OBSERVE = OBSERVE;
        CORIENT_ON = ON;
        CORIENT_REVERSE = REVERSE;
    }
    layouts {
        type corient_site = Site {
            name: name, rva: rva, resume: resume, taken: taken, x: x, y: y, pre_n: pre_n, post_n: post_n, pre: pre,
            post: post, orig: orig, pin: pin, pin_size: pin_size, pin_sha: pin_sha
        };
    }
}
