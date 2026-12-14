//! The pin check at arming: every hooked export and Lua global is the guard table's pinned entry this family can
//! hook, every money-walk function is the pinned one, and every slot ship's owner getter is GetTrueOwner. Checked
//! once; the answer stays.
use x4::{data, image};

use super::c_api;
use super::state::STATE;
use super::types::{HOOKS, LUA_NAMES};

/// True when every export, Lua global and money-walk function is the pinned one (uitrade_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let mut ok = true;
        let mut hook = 0;
        while ok && hook < HOOKS {
            let entry = c_api::export_entry(hook);
            ok = c_api::entry_ok(entry) != 0;
            if !ok {
                c_api::set_pin_failed_rva(if entry.is_null() { 0 } else { c_api::entry_rva(entry) });
            }
            c_api::set_hook_entry(hook, if ok { entry } else { x4::c::Opaque::NULL });
            hook += 1;
        }
        let mut name = 0;
        while ok && name < LUA_NAMES {
            let entry = c_api::lua_entry(name);
            ok = c_api::entry_ok(entry) != 0;
            if !ok {
                c_api::set_pin_failed_rva(if entry.is_null() { 0 } else { c_api::entry_rva(entry) });
            }
            name += 1;
        }
        let mut pin = 0;
        while ok && pin < c_api::pin_count() {
            ok = c_api::pin_holds(pin) != 0;
            if !ok {
                c_api::set_pin_failed_rva(c_api::pin_rva(pin));
            }
            pin += 1;
        }
        // The owner every slot ship answers: its vtable's owner slot is the pinned GetTrueOwner.
        if ok && c_api::pin_count() != 0 {
            let vtable = image::address(data::ship::global::VTABLE.rva);
            let entry = vtable.offset(data::component::slot::OWNER.offset()).load_plain::<usize>();
            ok = entry == image::address(data::object::proposed::rva::GET_TRUE_OWNER_352B10).value();
            if !ok {
                c_api::set_pin_failed_rva(data::ship::global::VTABLE.rva);
            }
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
    }
    STATE.pins_checked.get() == 1
}
