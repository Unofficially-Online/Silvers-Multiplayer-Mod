//! What the C unit sees of build RNG while C code still reads it (tools/dev/rust_shell.py). The page, its
//! trampoline, the site's state, the pins and the displacement swap stay C (c_kept.h).
use core::ffi::c_void;

use x4::Address;
use x4::c::{Opaque, Volatile, Word, c_char, c_int, c_uint};
use x4::data::{build_storage, container, random};

use super::state::STATE;
use super::types::{DOMAIN, KEY_NONE};
use super::{draw_keyed, lua_export, session_arm, site_check, status_write};

/// X4's Random::FloatRange(word, range) or a test's stand-in (C's brng_draw_fn).
pub type DrawFn = extern "C" fn(*mut u64, f32) -> f32;

/// `draw` on the thread's word as C passes it (NULL when there is none).
pub fn draw_word(draw: DrawFn, word: Option<Word<u64>>, range: f32) -> f32 {
    draw(word.map_or(core::ptr::null_mut(), Word::as_ptr), range)
}

/// The address of the thread's word (for the game time just before it).
pub fn word_address(word: Word<u64>) -> Address {
    Address::new(word.as_ptr() as usize)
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

/// The pins of the scheduler and the draw (kept C's brng_pins).
pub fn pins() -> bool {
    pins_c() != 0
}

/// The site: 0 X4's draw, 1 our page, -1 anything else (kept C's brng_state).
pub fn site_state() -> i32 {
    site_state_c()
}

/// The page holds our trampoline (kept C's brng_trampoline_ok of the page).
pub fn trampoline_ok() -> bool {
    trampoline_ok_c() != 0
}

/// A page within the call's reach; NULL when none (kept C's brng_alloc_page).
pub fn alloc_page() -> Address {
    alloc_page_c()
}

/// The trampoline written into the page, executable and flushed; false when a protection change failed.
pub fn page_write() -> bool {
    page_write_c() != 0
}

/// The site's displacement to our page (`ours`) or back to X4's draw, by compare-and-swap (kept C's
/// brng_cas of brng_rel, as brng_arm and brng_restore write it).
pub fn swap(ours: bool) -> bool {
    swap_c(x4::c::flag(ours)) != 0
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

x4::c_api! {
    module "determinism/random/build_rng" prefix x4brng;
    state {
        brng_installed: c_int = STATE.installed;
        brng_restored: c_int = STATE.restored;
        brng_done: c_int = STATE.done;
        brng_page: Address = STATE.page;
        brng_keyed: u64 = STATE.keyed;
        brng_loading: u64 = STATE.loading;
        brng_native: u64 = STATE.native;
        brng_unmapped: u64 = STATE.unmapped;
        brng_fallback: u64 = STATE.fallback;
        brng_failures: Volatile<i64> = STATE.failures;
        brng_stage: *const c_char = STATE.stage;
    }
    functions {
        fn brng_run(draw: Option<extern "C" fn(*mut u64, f32) -> f32>, word: *mut u64, range: f32,
                    storage: *const c_void) -> f32 =
            draw_keyed::run(draw.expect("draw"), Word::from_c(word), range, Address::new(storage as usize));
        fn brng_draw(word: *mut u64, range: f32, storage: Opaque) -> f32 =
            draw_keyed::draw(Word::from_c(word), range, Address::new(storage.value()));
        fn brng_arm() -> c_int = x4::c::flag(session_arm::arm());
        fn brng_owned() -> c_int = x4::c::flag(site_check::owned());
        fn brng_check() -> c_int = x4::c::flag(site_check::check());
        fn brng_restore() = site_check::restore();
        fn brng_status(out: *mut c_char, capacity: usize) -> c_int =
            x4::c::row(out, capacity, status_write::status_write);
    }
    lua {
        lua_build_rng = lua_export::build_rng;
        lua_build_rng_status = lua_export::build_rng_status;
    }
    imports {
        fn world_identity_key_c(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn world_identity_installed_c() -> c_int = "world_identity_installed";
        fn pins_c() -> c_int = "brng_pins()";
        fn site_state_c() -> c_int = "brng_state()";
        fn trampoline_ok_c() -> c_int = "brng_trampoline_ok(brng_page)";
        fn alloc_page_c() -> Address = "brng_alloc_page()";
        fn page_write_c() -> c_int = "brng_page_write()";
        fn swap_c(ours: c_int) -> c_int =
            "ours ? brng_cas(brng_rel(X4P(BRNG_DRAW)), brng_rel(brng_page)) : brng_cas(brng_rel(brng_page), brng_rel(X4P(BRNG_DRAW)))";
        fn accept_ui_c() -> c_int = "accept_ui()";
    }
    constants {
        BRNG_DOMAIN = DOMAIN;
        BRNG_SITE = container::site::SCHEDULE_BUILD_UPDATE_DRAW_CALL.rva;
        BRNG_DRAW = random::function::FLOAT_RANGE.rva;
        BRNG_SCHEDULER = build_storage::proposed::function::SCHEDULE_UPDATE.rva;
        WORLD_KEY_NONE = KEY_NONE;
    }
    c_includes {
        "determinism/random/build_rng/c_kept.h";
    }
}
