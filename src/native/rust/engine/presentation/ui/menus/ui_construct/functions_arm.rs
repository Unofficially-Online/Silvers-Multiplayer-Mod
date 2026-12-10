//! Arming: X4's functions bound into the table, the counters and the window reset (C's uicons_bind_image and
//! uicons_reset, called by ui_build's arming).
use x4::data::{build_task, container, holo_map, lua, macro_db, memory, upgrade_plan};
use x4::{CText, image};

use super::c_api;
use super::state::STATE;
use super::types::Functions;

/// X4's functions this module calls, at their image addresses.
pub fn bind() {
    STATE.functions.set(Functions {
        holomap: image::address(holo_map::proposed::function::HOLOMAP_FROM_ID.rva).as_c_fn(),
        find_macro: image::address(macro_db::proposed::function::FIND.rva).as_c_fn(),
        counts: image::address(lua::proposed::function::GET_CONSTRUCTION_MAP_ITEM_LOADOUT_COUNTS2.rva)
            .as_c_fn(),
        loadout: image::address(lua::proposed::function::GET_CONSTRUCTION_MAP_ITEM_LOADOUT2.rva).as_c_fn(),
        upgrade_empty: image::address(upgrade_plan::proposed::rva::IS_EMPTY).as_c_fn(),
        upgrade_init: image::address(upgrade_plan::proposed::rva::INIT).as_c_fn(),
        upgrade_free: image::address(upgrade_plan::proposed::function::FREE.rva).as_c_fn(),
        upgrade_from: image::address(upgrade_plan::proposed::function::FROM_LOADOUT.rva).as_c_fn(),
        build_context: image::address(container::proposed::function::BUILD_CONTEXT.rva).as_c_fn(),
        allocate: image::address(memory::function::ALLOCATE.rva).as_c_fn(),
        build_task: image::address(build_task::proposed::function::CONSTRUCT_3AA1D0.rva).as_c_fn(),
    });
}

/// The counters (ui_build's) and the window at arming.
pub fn reset() {
    c_api::counters_clear();
    c_api::set_last_why(CText::of(c"-"));
    STATE.ids_window.set(0);
    c_api::ids_counters_clear();
}
