//! The sentinel: a userdata with its generation and a __gc in the kept state's registry, so the state's end (lua_close)
//! or its replacement makes us forget the state.
use core::ffi::c_int;

use x4::Address;
use x4::c::Opaque;

use super::c_api;
use super::state::STATE;
use super::types::{NO_REF, REGISTRY, SENTINEL};

/// The sentinel's __gc: only the current one forgets the kept state (C: hbox_sentinel_gc).
pub fn forget(state: Opaque) -> c_int {
    let mark = c_api::lua_touserdata(state, 1);
    if !mark.is_null() && mark.load_plain::<u64>() == STATE.generation.get() && !STATE.lua.get().is_null() {
        STATE.lua.set(Opaque::NULL);
        STATE.reference.set(NO_REF);
        STATE.closed.bump();
    }
    0
}

/// Under lua_cpcall: the userdata with the generation at 1, its metatable with __gc, kept in the registry under
/// the sentinel's key; a failed allocation is a Lua error there (C: hbox_sentinel_make).
pub fn make(state: Opaque) -> c_int {
    let generation = c_api::lua_touserdata(state, 1);
    let mark: Address = c_api::lua_newuserdata(state, size_of::<u64>()); // 2
    mark.store_plain::<u64>(if generation.is_null() { 0 } else { generation.load_plain::<u64>() });
    c_api::lua_createtable(state, 0, 1); // 3: its metatable
    c_api::lua_pushcclosure(state, Some(c_api::sentinel_gc_function()), 0);
    c_api::lua_setfield(state, 3, x4::CText::of(c"__gc"));
    c_api::lua_setmetatable(state, 2);
    c_api::lua_setfield(state, REGISTRY, x4::CText::of(SENTINEL)); // pops the userdata
    0
}
