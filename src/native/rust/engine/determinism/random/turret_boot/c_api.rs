//! What the C unit sees of turret boot while C code still reads it (tools/dev/rust_shell.py).
use x4::Address;
use x4::c::{Opaque, Volatile, c_char, c_int};
use x4::data::{defensible, turret_manager};

use super::state::STATE;
use super::{lua_export, session_arm, status_write, updates_filter};

/// The pins of the site and the two moves before it (the kept C part tboot_pins).
pub fn pins() -> bool {
    pins_c() != 0
}

/// The page, its trampoline and the call swap (the kept C part tboot_install; it sets why on a refusal).
pub fn install() -> bool {
    install_c() != 0
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

x4::c_api! {
    module "determinism/random/turret_boot" prefix x4tboot;
    state {
        tboot_armed: c_int = STATE.armed;
        tboot_installed: c_int = STATE.installed;
        tboot_why: *const c_char = STATE.why;
        tboot_check_why: *const c_char = STATE.check_why;
        tboot_page: Address = STATE.page;
        tboot_patched: [u8; 5] = STATE.patched;
        tboot_calls: Volatile<i64> = STATE.calls;
        tboot_run: Volatile<i64> = STATE.run;
        tboot_skipped: Volatile<i64> = STATE.skipped;
        tboot_foreign: Volatile<i64> = STATE.foreign;
        tboot_original_test: Option<extern "C" fn(Opaque, Opaque)> = STATE.original_test;
    }
    functions {
        fn tboot_before_steps() -> c_int = x4::c::flag(updates_filter::before_steps());
        fn tboot_update(manager: Opaque, turret: Opaque) = updates_filter::update(manager, turret);
        fn tboot_arm() -> c_int = x4::c::flag(session_arm::arm());
        fn tboot_status(out: *mut c_char, capacity: usize) -> c_int =
            x4::c::row(out, capacity, status_write::status_write);
    }
    lua {
        lua_turret_boot = lua_export::turret_boot;
        lua_turret_boot_status = lua_export::turret_boot_status;
    }
    imports {
        fn pins_c() -> c_int = "tboot_pins()";
        fn install_c() -> c_int = "tboot_install()";
        fn accept_ui_c() -> c_int = "accept_ui()";
    }
    constants {
        TBOOT_SITE = defensible::proposed::site::SHIP_TURRET_UPDATE_CALL.rva;
        TBOOT_UPDATE = turret_manager::proposed::function::UPDATE_WEAPON_MODE.rva;
    }
    c_includes {
        "determinism/random/turret_boot/c_kept.h";
    }
}
