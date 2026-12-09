//! What the C unit sees of map specs while C code still reads it (tools/dev/rust_shell.py): the state under its C
//! names (map_fresh reads the wants and the page), the entry hook X4 calls, the kept C arm (c_kept.h: the page and
//! the jump), and the neighbours: view_points (the scope), tempzone_order (IsClass), pilot_stock_view (the CAS).
use core::ffi::{c_int, c_uint, c_void};

use x4::c::{Volatile, flag, row};
use x4::data::component;
use x4::{Address, CText};

use super::state::{SCOPES, STATE};
use super::types::{MODE_BLOCK, MODE_OBSERVE, MODE_OFF, WANTS, Want};
use super::{hook_restore, lua_export, spec_filter, status_write};

/// X4's AddCacheSpecification(component, kind, &flags, truncation class, interval) (C: mspec_fn).
pub type SpecFn = extern "C" fn(*mut c_void, u32, *const u32, u32, f64);
/// A test's class of a component (C: mspec_class_test).
pub type ClassFn = extern "C" fn(*const c_void) -> c_uint;

/// The trampoline's offset on this module's near page (X4's first instruction, then on) (C: MSPEC_TRAMPOLINE).
pub const TRAMPOLINE: usize = 0x40;
/// No client-local scope (view_points' VIEW_UI_NONE).
pub const SCOPE_NONE: u32 = 0;
/// The scopes the row shows, in its order: present, view, dispatch, render, slot 6, camera (VIEW_UI_*).
pub const SCOPES_SHOWN: [u32; 6] = [1, 2, 3, 4, 5, 6];

/// C's `accept_ui()`.
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

/// The client-local view scope open now (C: view_ui_scope(), a stack walk).
pub fn view_scope() -> u32 {
    view_scope_c()
}

/// X4's IsClass of `object` as tempzone_order asks it (C: tz_is_class).
pub fn is_class(object: Address, class: u32) -> bool {
    is_class_c(object, class) != 0
}

/// A test's class of `object`.
pub fn class_of_test(test: ClassFn, object: Address) -> u32 {
    test(object.value() as *const c_void)
}

/// The trampoline on this module's page as X4's function.
pub fn trampoline() -> SpecFn {
    STATE.page.get().offset(TRAMPOLINE).as_c_fn::<SpecFn>().expect("mspec_page trampoline")
}

/// X4's function (or the test's) with the call's arguments as they came.
pub fn call_original(
    original: SpecFn,
    object: Address,
    kind: u32,
    flags: Address,
    truncation: u32,
    interval: f64,
) {
    original(object.value() as *mut c_void, kind, flags.value() as *const u32, truncation, interval);
}

/// The entry still holds our jump.
pub fn entry_holds_jump() -> bool {
    entry_holds_jump_c() != 0
}

/// X4's entry bytes back by the CAS.
pub fn entry_restore() -> bool {
    entry_restore_c() != 0
}

/// The kept C arm (mspec_arm: pins, page, stub, trampoline, the jump).
pub fn arm(mode: c_int) -> bool {
    arm_c(mode) != 0
}

x4::c_api! {
    module "presentation/ui/map_specs" prefix x4mspec;
    state {
        mspec_patched: [u8; 5] = STATE.patched;
        mspec_page: Address = STATE.page;
        mspec_installed: c_int = STATE.installed;
        mspec_mode: c_int = STATE.mode;
        mspec_why: CText = STATE.why;
        mspec_calls: Volatile<i64> = STATE.calls;
        mspec_views: Volatile<i64> = STATE.views;
        mspec_local: Volatile<i64> = STATE.local;
        mspec_refused: Volatile<i64> = STATE.refused;
        mspec_scope: [Volatile<i64>; 7] = STATE.scope;
        mspec_last: Volatile<i64> = STATE.last;
        mspec_original_test: Option<extern "C" fn(*mut c_void, u32, *const u32, u32, f64)> = STATE.original_test;
        mspec_scope_test: Option<extern "C" fn() -> c_uint> = STATE.scope_test;
        mspec_wants: [Want; 64] = STATE.wants;
        mspec_asked_sector: Volatile<i64> = STATE.asked_sector;
        mspec_asked_highway: Volatile<i64> = STATE.asked_highway;
        mspec_asked_other: Volatile<i64> = STATE.asked_other;
        mspec_wants_full: Volatile<i64> = STATE.wants_full;
        mspec_class_test: Option<extern "C" fn(*const c_void) -> c_uint> = STATE.class_test;
    }
    functions {
        fn mspec_class(object: Address) -> c_uint = spec_filter::class(object);
        #[hook] fn mspec_add(object: *mut c_void, kind: u32, flags: *const u32, truncation: u32, interval: f64) =
            spec_filter::add(Address::new(object as usize), kind, Address::new(flags as usize), truncation, interval);
        fn mspec_intact() -> c_int = flag(hook_restore::intact());
        fn mspec_restore() = hook_restore::restore();
        fn mspec_status(out: *mut core::ffi::c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
    }
    lua {
        lua_map_specs = lua_export::map_specs;
        lua_map_specs_status = lua_export::map_specs_status;
    }
    imports {
        fn accept_ui_c() -> c_int = "accept_ui()";
        fn view_scope_c() -> c_uint = "view_ui_scope()";
        fn is_class_c(object: Address, class: c_uint) -> c_int = "tz_is_class(object, class)";
        fn entry_holds_jump_c() -> c_int = "!memcmp(X4B(pnat_base, MSPEC_FN), mspec_patched, 5)";
        fn entry_restore_c() -> c_int = "pview_cas(MSPEC_FN, mspec_patched, mspec_head, 5)";
        fn arm_c(mode: c_int) -> c_int = "mspec_arm(mode)";
    }
    constants {
        MSPEC_OFF = MODE_OFF;
        MSPEC_BLOCK = MODE_BLOCK;
        MSPEC_OBSERVE = MODE_OBSERVE;
        MSPEC_WANTS = WANTS;
        MSPEC_TRAMPOLINE = TRAMPOLINE;
        MSPEC_KIND_VIEW = component::proposed::CACHE_SPEC_KIND_VIEW;
        MSPEC_MAP_FLAGS = component::proposed::CACHE_SPEC_FLAGS_PARENT_AND_POSE;
        MSPEC_MAP_TRUNCATION = x4::data::class_id::proposed::OBJECT;
        MSPEC_CLASS_SECTOR = component::CLASS_SECTOR;
        MSPEC_CLASS_HIGHWAY = component::proposed::CLASS_HIGHWAY;
        MSPEC_FN = component::function::ADD_CACHE_SPECIFICATION.rva;
        VIEW_UI_SCOPES = SCOPES;
        VIEW_UI_NONE = SCOPE_NONE;
        VIEW_UI_PRESENT = SCOPES_SHOWN[0];
        VIEW_UI_VIEW = SCOPES_SHOWN[1];
        VIEW_UI_DISPATCH = SCOPES_SHOWN[2];
        VIEW_UI_RENDER = SCOPES_SHOWN[3];
        VIEW_UI_SLOT6 = SCOPES_SHOWN[4];
        VIEW_UI_CAMERA = SCOPES_SHOWN[5];
    }
    layouts {
        type mspec_want = Want { runtime: runtime, tick: tick };
    }
    c_includes {
        "presentation/ui/map_specs/c_kept.h";
    }
}
