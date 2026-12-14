//! The gate checks the same SetVelocity address it installed. Tests also call the state reader and swap.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use core::ffi::c_void;

use x4::Address;
use x4::c::*;
use x4::data::navigation_controller::{function, proposed};

use super::trace::{ACTORS, LIMIT};
use super::{calls_record, entry_install, lua_export};

/// The C test passes eight words. Keep the guarded copy to its actual buffer, including on a partial read.
fn state(controller: Opaque, out: *mut u32) -> i32 {
    let Some(source) = calls_record::velocity_address(Address::new(controller.value())) else {
        return 0;
    };
    read_velocity(source, out)
}

x4::c_api! {
    module "diagnostics/traces/velocity" prefix x4vel;
    functions {
        fn velocity_state(controller: Opaque, out: *mut u32) -> c_int = state(controller, out);
        #[return_address] fn velocity_move(controller: Opaque, value: *const c_void, ret: Address) =
            calls_record::observe(Address::new(controller.value()), Address::new(value as usize), ret);
        fn velocity_swap(expected: Opaque, value: Opaque) -> c_int =
            flag(entry_install::swap(Address::new(expected.value()), Address::new(value.value())));
        fn velocity_install() -> c_int = flag(entry_install::install());
        fn velocity_restore() = entry_install::restore();
    }
    lua {
        lua_velocity = lua_export::velocity;
    }
    imports {
        fn actor_component(index: c_uint) -> Address = "actor_components[index]";
        fn actor_id(index: c_uint) -> u64 = "actor_ids[index]";
        fn ship_number(actor: f64) -> c_int = "actor_number_is_ship(actor)";
        fn observe_owner(controller: Address, offset: c_uint) =
            "registry_observe_owner(controller, offset, REGISTRY_VELOCITY)";
        fn installed() -> c_int = "velocity_installed";
        fn set_installed(value: c_int) = "velocity_installed = value";
        fn set_restored(value: c_int) = "velocity_restored = value";
        fn restored() -> c_int = "velocity_restored";
        fn count_call() = "++velocity_calls";
        fn failure() = "++velocity_failures";
        fn wrapper() -> Address = "(unsigned char *)(void *)velocity_move";
        fn read_velocity(source: Address, out: *mut u32) -> c_int = "read_local(source, out, 32)";
    }
    constants {
        ACTOR_CAPACITY = ACTORS;
        VELOCITY_MAX = LIMIT;
        VELOCITY_ENTRY = proposed::site::VTABLE_SET_VELOCITY.rva;
        VELOCITY_MOVE = function::SET_VELOCITY.rva;
    }
}
