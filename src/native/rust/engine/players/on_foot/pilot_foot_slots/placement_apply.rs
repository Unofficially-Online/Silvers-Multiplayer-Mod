//! The stand-up's placement, as X4's own stand-up places its player.
use x4::Address;
use x4::data::{class_id, component, connection_record, tags};

use super::at;
use super::c_api;
use super::seats_find::{is_of, seat_lookup};

/// Where a stand-up put the player.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Placed {
    /// No seat connection found: P_k stands where the first update put it, at its seat.
    Nowhere = 0,
    /// X4's direct placement.
    Direct = 1,
    /// X4's placement of a connection with the get-up tag.
    Tagged = 2,
}

/// The stand-up's placement of slot k's player, in its scope with this client's first-person flags held, after the
/// FPC's first update: X4's choice of the tagged or the direct placement (pfslot_place; callers catch faults).
pub fn place(k: u32) -> Placed {
    let player_object = c_api::slot_player(k);
    let mut out = [Address::NULL; 2];
    let record = seat_lookup(player_object, &mut out);
    let [target, connection] = out;
    if target.is_null()
        || connection.is_null()
        || !is_of(target, class_id::proposed::POSITIONAL as i32, component::slot::IS_REAL_CLASS.offset())
    {
        return Placed::Nowhere;
    }
    let tag = at(tags::global::TAG_GET_UP.rva).load_plain::<i32>();
    if !record.is_null() && c_api::tag_has(record.offset(connection_record::proposed::TAGS), &tag) != 0 {
        let name = record.offset(connection_record::proposed::NAME).load_plain::<Address>();
        c_api::place_tagged(c_api::slot_player(k), target, name, 1);
        return Placed::Tagged;
    }
    c_api::place(c_api::slot_player(k), target, 1);
    Placed::Direct
}
