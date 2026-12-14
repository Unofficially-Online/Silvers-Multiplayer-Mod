//! Params trace in the gate. The words and the swap taking two unsigned 128-bit arguments stay C.
use x4::Address;
use x4::c::*;
use x4::data::navigation_controller::proposed::function::UPDATE_ENGINE_PARAMETERS;

use super::trace::{ACTORS, LIMIT};
use super::{calls_record, entry_install, lua_export};

x4::c_api! {
    module "diagnostics/traces/params_trace" prefix x4params;
    functions {
        #[return_address] fn params_observe(controller: Opaque, dest: Opaque, base: u8, ret: Address) =
            calls_record::observe(Address::new(controller.value()), Address::new(dest.value()), base, ret);
        fn params_install() -> c_int = flag(entry_install::install());
        fn params_restore() = entry_install::restore();
    }
    lua {
        lua_params = lua_export::params;
    }
    imports {
        fn actor_component(index: c_uint) -> Address = "actor_components[index]";
        fn actor_id(index: c_uint) -> u64 = "actor_ids[index]";
        fn ship_number(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn observe_owner(controller: Address, offset: c_uint) =
            "registry_observe_owner(controller, offset, REGISTRY_PARAMS)";
        fn installed() -> c_int = "params_installed";
        fn set_installed(value: c_int) = "params_installed = value";
        fn set_restored(value: c_int) = "params_restored = value";
        fn restored() -> c_int = "params_restored";
        fn count_call() = "++params_trace_calls";
        fn failure() = "++params_trace_failures";
        fn wrapper() -> Address = "(unsigned char *)(void *)params_observe";
        fn original_word() -> Address = "(unsigned char *)&params_original_word";
        fn patched_word() -> Address = "(unsigned char *)&params_patched_word";
        fn install_word() -> c_int = "params_swap(params_original_word, params_patched_word)";
        fn restore_word() -> c_int = "params_swap(params_patched_word, params_original_word)";
    }
    constants {
        ACTOR_CAPACITY = ACTORS;
        PARAMS_TRACE_MAX = LIMIT;
        PARAMS_ENTRY = UPDATE_ENGINE_PARAMETERS.rva;
    }
    c_includes {
        "diagnostics/traces/params_trace/c_kept.h";
    }
}
