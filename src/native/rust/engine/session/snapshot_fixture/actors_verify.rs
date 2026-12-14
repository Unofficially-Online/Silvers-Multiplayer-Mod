//! Each refusal records the first failed check. The navigation check also reports every pointer read so far.
use core::ffi::CStr;

use x4::{Address, CText};

use super::c_api::{self as c, Finder};
use super::types::{BARE, DRIFT, LOST, NAV, OTHER, View};
use super::{status_write, x4_needs as game};

/// Verify the imported object against the lookup, portable identity, ship class and expected macro.
fn check_object(i: usize, find: Finder) -> Result<(), &'static CStr> {
    let object = c::object(i);
    let expected = if i < 6 { c"ship_arg_s_fighter_01_a_macro" } else { c"ship_xen_s_fighter_01_a_macro" };
    if !find.available() {
        return Err(c"map");
    }
    if c::imports_for(i) != 1 || c::runtime(i) == 0 || object.is_null() {
        return Err(c"imports");
    }
    if find.object(c::runtime(i)) != object {
        return Err(c"find");
    }
    if c::lookup(c::runtime(i)) != c::saved(i) {
        return Err(c"identity");
    }
    let id = game::runtime(object).ok_or(c"identity")?;
    if id != c::runtime(i) {
        return Err(c"identity");
    }
    if !game::ship(object) {
        return Err(c"class");
    }
    if !game::macro_matches(object, expected.to_bytes_with_nul()) {
        return Err(c"macro");
    }
    Ok(())
}

/// Publish the subcheck even when the caller only needs a yes or no.
pub fn object(i: usize, find: Finder) -> bool {
    let result = check_object(i, find);
    c::set_object_check(CText::of(result.err().unwrap_or(c"ok")));
    result.is_ok()
}

/// The pointer values retained for the boundary row, initialized to null before the first read.
pub struct Checks {
    /// Imported ship at entry to the navigation check.
    pub ship: Address,
    /// Movement controller.
    pub controller: Address,
    /// Controller vtable.
    pub table: Address,
    /// Controller's owning object.
    pub owner: Address,
    /// Navigation slots.
    pub slots: Address,
    /// Navigation parameters.
    pub parameters: Address,
    /// Back-reference to the ship in the agent.
    pub agent_owner: Address,
}

impl Checks {
    /// Preserve each guarded read and its partial output before testing the next field.
    fn verify(&mut self, i: usize, find: Finder) -> Result<(), &'static CStr> {
        if !object(i, find) {
            return Err(c"object");
        }
        if !c::read_pointer(game::controller(self.ship), &mut self.controller) {
            return Err(c"controller_read");
        }
        if self.controller.is_null() {
            return Err(c"controller_null");
        }
        if !c::read_pointer(self.controller, &mut self.table) {
            return Err(c"vtable_read");
        }
        if self.table != game::navigation_table() {
            return Err(c"vtable");
        }
        if !c::read_pointer(game::owner(self.controller), &mut self.owner) || self.owner != self.ship {
            return Err(c"owner");
        }
        if !c::read_pointer(game::slots(self.controller), &mut self.slots)
            || self.slots.is_null()
            || game::low(self.slots)
        {
            return Err(c"slots");
        }
        if !c::read_pointer(game::parameters(self.controller), &mut self.parameters)
            || self.parameters != game::agent(self.slots)
        {
            return Err(c"parameters");
        }
        if !c::read_pointer(game::agent_owner(self.parameters), &mut self.agent_owner)
            || self.agent_owner != self.ship
        {
            return Err(c"agent_owner");
        }
        Ok(())
    }
}

/// Return slots only after the entire navigation check succeeds.
pub fn native(i: usize, find: Finder) -> Option<Address> {
    let mut checks = Checks {
        ship: c::object(i),
        controller: Address::NULL,
        table: Address::NULL,
        owner: Address::NULL,
        slots: Address::NULL,
        parameters: Address::NULL,
        agent_owner: Address::NULL,
    };
    let result = checks.verify(i, find);
    status_write::checks(&checks, result.err().unwrap_or(c"ok"));
    result.ok().map(|()| checks.slots)
}

/// When navigation fails but the object remains valid, inspect its controller again for a wreck.
pub fn view(i: usize, find: Finder) -> View {
    if let Some(slots) = native(i, find) {
        return View { kind: NAV, slots };
    }
    if c::object_failed() != 0 {
        return View::without_agent(LOST);
    }
    let Some(controller) = game::controller(c::object(i)).read::<Address>() else {
        return View::without_agent(OTHER);
    };
    if controller.is_null() {
        return View::without_agent(BARE);
    }
    let kind = if controller.read() == Some(game::drift_table()) { DRIFT } else { OTHER };
    View::without_agent(kind)
}
