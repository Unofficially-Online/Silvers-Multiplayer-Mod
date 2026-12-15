//! What the C unit sees of engine RNG while C code still reads it (tools/dev/rust_shell.py). The page, its
//! trampoline, the site's state, the pins and the displacement swap stay C (c_kept.h).
use core::ffi::c_void;

use x4::Address;
use x4::c::{Opaque, Volatile, Word, c_char, c_int, c_uint};
use x4::data::{navigation_controller, random};

use super::state::STATE;
use super::types::{ATTACH_STREAM, DOMAIN, KEY_NONE, LOAD_STREAM};
use super::{draw_keyed, lua_export, session_arm, site_check, status_write};

/// X4's Random::FloatRange(word, range) or a test's stand-in (C's erng_draw_fn).
pub type DrawFn = extern "C" fn(*mut u64, f32) -> f32;

/// `draw` on the thread's word as C passes it (NULL when there is none).
pub fn draw_word(draw: DrawFn, word: Option<Word<u64>>, range: f32) -> f32 {
    draw(word.map_or(core::ptr::null_mut(), Word::as_ptr), range)
}

/// The 9.00 RVA of a pointer inside the image (C: `vt >= image && vt < X4B(image, end)`, then X4RB), else None.
pub fn image_rva(pointer: u64) -> Option<u64> {
    let base = x4::image::base() as usize as u64;
    let end = x4::image::b(x4::image::base(), x4::image::IMAGE_SPAN) as usize as u64;
    (pointer >= base && pointer < end).then(|| x4::image::rva900((pointer - base) as usize) as u64)
}

/// The saved or created key of a runtime ID, 0 when none; writes the class (determinism/creation/world_identity.h).
pub fn world_identity_key(runtime: u64, klass: &mut u32) -> u64 {
    world_identity_key_c(runtime, klass)
}

/// The world identity map is installed (an arming need).
pub fn world_identity_installed() -> bool {
    world_identity_installed_c() != 0
}

/// The pins of the listener's blocks and the draw (kept C's erng_pins).
pub fn pins() -> bool {
    pins_c() != 0
}

/// The site: 0 X4's draw, 1 our page, -1 anything else (kept C's erng_state).
pub fn site_state() -> i32 {
    site_state_c()
}

/// The page holds our trampoline (kept C's erng_trampoline_ok of the page).
pub fn trampoline_ok() -> bool {
    trampoline_ok_c() != 0
}

/// A page within the call's reach; NULL when none (kept C's erng_alloc_page).
pub fn alloc_page() -> Address {
    alloc_page_c()
}

/// The trampoline written into the page, executable and flushed; false when a protection change failed.
pub fn page_write() -> bool {
    page_write_c() != 0
}

/// The site's displacement to our page (`ours`) or back to X4's draw, by compare-and-swap (kept C's
/// erng_cas of erng_rel, as erng_arm and erng_restore write it).
pub fn swap(ours: bool) -> bool {
    swap_c(x4::c::flag(ours)) != 0
}

/// Validate the combined refresh and event fields using the same limit as the Lua binding.
pub fn status_done(out: &mut [u8], n: i32) -> i32 {
    status_done_c(out.as_mut_ptr().cast::<c_char>(), out.len(), n)
}

/// The engine events' status fields after the row (determinism/scripts/engine_event.h's eev_status); their
/// length.
pub fn engine_event_status(out: &mut [u8]) -> i32 {
    eev_status_c(Address::new(out.as_mut_ptr() as usize), out.len())
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// Arm the optional controller attach call on the listener's page.
pub fn attach_arm() {
    STATE.attach_keyed.set(0);
    attach_arm_c();
}

/// Both the attach call and trampoline must remain ours when armed.
pub fn attach_owned() -> bool {
    attach_owned_c() != 0
}

/// Verify the surrounding instructions only when we swapped the call.
pub fn attach_changed() -> bool {
    STATE.attach_done.get() != 0 && attach_pins_c() == 0
}

/// Restore the attach call before restoring the listener.
pub fn attach_restore() {
    attach_restore_c();
}

x4::c_api! {
    module "determinism/random/engine_rng" prefix x4erng;
    state {
        erng_installed: c_int = STATE.installed;
        erng_restored: c_int = STATE.restored;
        erng_done: c_int = STATE.done;
        erng_page: Address = STATE.page;
        erng_keyed: u64 = STATE.keyed;
        erng_native: u64 = STATE.native;
        erng_unmapped: u64 = STATE.unmapped;
        erng_fallback: u64 = STATE.fallback;
        erng_load: u64 = STATE.load;
        erng_attach_keyed: u64 = STATE.attach_keyed;
        erng_attach_installed: c_int = STATE.attach_installed;
        erng_attach_done: c_int = STATE.attach_done;
        erng_attach_stage: *const c_char = STATE.attach_stage;
        erng_failures: Volatile<i64> = STATE.failures;
        erng_stage: *const c_char = STATE.stage;
    }
    functions {
        fn erng_run(draw: Option<extern "C" fn(*mut u64, f32) -> f32>, word: *mut u64, range: f32,
                    ship: *const c_void) -> f32 =
            draw_keyed::run(draw.expect("draw"), Word::from_c(word), range, Address::new(ship as usize));
        fn erng_draw(word: *mut u64, range: f32, ship: Opaque) -> f32 =
            draw_keyed::draw(Word::from_c(word), range, Address::new(ship.value()));
        fn erng_attach_run(draw: Option<extern "C" fn(*mut u64, f32) -> f32>, word: *mut u64, range: f32,
                    ship: *const c_void) -> f32 =
            draw_keyed::attach_run(draw.expect("draw"), Word::from_c(word), range, Address::new(ship as usize));
        fn erng_attach_draw(word: *mut u64, range: f32, ship: Opaque) -> f32 =
            draw_keyed::attach_run(random::function::FLOAT_RANGE.as_c_fn(), Word::from_c(word), range, Address::new(ship.value()));
        fn erng_arm() -> c_int = x4::c::flag(session_arm::arm());
        fn erng_owned() -> c_int = x4::c::flag(site_check::owned());
        fn erng_check() -> c_int = x4::c::flag(site_check::check());
        fn erng_restore() = site_check::restore();
        fn erng_status(out: *mut c_char, capacity: usize) -> c_int =
            x4::c::row(out, capacity, status_write::status_write);
    }
    lua {
        lua_engine_refresh_rng = lua_export::engine_refresh_rng;
        lua_engine_refresh_rng_status = lua_export::engine_refresh_rng_status;
    }
    imports {
        fn world_identity_key_c(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn world_identity_installed_c() -> c_int = "world_identity_installed";
        fn pins_c() -> c_int = "erng_pins()";
        fn attach_arm_c() -> c_int = "erng_attach_arm()";
        fn attach_owned_c() -> c_int = "erng_attach_owned()";
        fn attach_pins_c() -> c_int = "erng_attach_pins()";
        fn attach_restore_c() = "erng_attach_restore()";
        fn site_state_c() -> c_int = "erng_state()";
        fn trampoline_ok_c() -> c_int = "erng_trampoline_ok(erng_page)";
        fn alloc_page_c() -> Address = "erng_alloc_page()";
        fn page_write_c() -> c_int = "erng_page_write()";
        fn swap_c(ours: c_int) -> c_int =
            "ours ? erng_cas(erng_rel(X4P(ERNG_DRAW)), erng_rel(erng_page)) : erng_cas(erng_rel(erng_page), erng_rel(X4P(ERNG_DRAW)))";
        fn status_done_c(out: *mut c_char, capacity: usize, n: c_int) -> c_int =
            "srow_done(\"engine_refresh_rng_status\", out, capacity, n)";
        fn eev_status_c(out: Address, capacity: usize) -> c_int = "eev_status((char *)out, capacity)";
        fn accept_ui_c() -> c_int = "accept_ui()";
    }
    constants {
        ERNG_DOMAIN = DOMAIN;
        ERNG_LOAD_STREAM = LOAD_STREAM;
        ERNG_ATTACH_STREAM = ATTACH_STREAM;
        ERNG_SITE = navigation_controller::site::UPDATE_ENGINE_PARAMETERS_DELAY_DRAW_CALL.rva;
        ERNG_DRAW = random::function::FLOAT_RANGE.rva;
        WORLD_KEY_NONE = KEY_NONE;
    }
    c_includes {
        "determinism/random/engine_rng/c_kept.h";
    }
}
