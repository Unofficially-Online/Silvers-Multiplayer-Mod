//! Lua: gate.body1_mass_census(), the census row (C's lua/body_mass_lua.h).
use x4::data::{component, destructible};
use x4::lua::Lua;
use x4::{Address, Row, gate};

use super::c_api;
use super::census_count::{census, census_text, manager};
use super::types::{Census, IFACE_OFFSET, ReadFn};

/// Fixture slots the search walks (the registry's ACTOR_CAPACITY).
const ACTOR_SLOTS: u32 = 30;

/// The manager behind the first bound ship's first record: its slot still holds its ship, its record reads.
fn first_manager(read: ReadFn) -> Option<Address> {
    for actor in 1..=ACTOR_SLOTS {
        let object = c_api::actor_component(actor - 1);
        if !c_api::actor_is_ship(actor) || object.is_null() {
            continue;
        }
        if object.offset(component::RUNTIME_ID.offset).read::<u64>() != Some(c_api::actor_id(actor - 1)) {
            continue;
        }
        let mut record = Address::NULL;
        let at = object.offset(destructible::PHYSICS_RECORDS);
        let dest = (&mut record as *mut Address).cast();
        if read(at.as_c().cast_const().cast(), dest, 8) == 0 || record.is_null() {
            continue;
        }
        if let Some(found) = manager(read, object, record, IFACE_OFFSET).filter(|m| !m.is_null()) {
            return Some(found);
        }
    }
    None
}

/// gate.body1_mass_census(): all bodies of the manager behind the first bound ship (not only the fixture's);
/// nil outside a session, off the UI thread, or without a manager. Read only.
pub fn body1_mass_census(lua: &mut Lua) -> i32 {
    let read = Address::new(c_api::sample_read_address()).as_c_fn::<ReadFn>();
    let Some(read) = read.filter(|_| gate::active() && gate::on_frame_thread()) else {
        lua.push_nil();
        return 1;
    };
    let mut c = Census::default();
    if !first_manager(read).is_some_and(|m| census(read, m, &mut c)) {
        lua.push_nil();
        return 1;
    }
    let mut out = [0u8; 256];
    let length = {
        let mut row = Row::begin(&mut out);
        census_text(&c, &mut row)
    };
    lua.push_text(&out[..usize::try_from(length).unwrap_or(0).min(out.len())]);
    1
}
