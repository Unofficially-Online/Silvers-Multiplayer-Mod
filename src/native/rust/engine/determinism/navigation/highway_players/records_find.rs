//! A highway's player: slot one when its ship is in it, else its recorded player 2..N ship while the record holds,
//! else the first seated player 2..N ship in it.
use x4::Address;

use super::c_api::{PLAYER_SLOTS, seated_ship};
use super::ships_read::{is_in_highway, read_id};
use super::state::STATE;
use super::types::{RECORDS, Record};

/// A record holds while its ship lives (its ID unchanged) and is still in its highway.
pub fn is_live(record: &Record) -> bool {
    !record.ship.is_null() && read_id(record.ship) == record.id && is_in_highway(record.ship, record.highway)
}

/// The highway's recorded player while its record holds, else NULL (the lock held by the caller).
pub fn find_record(highway_object: Address) -> Address {
    for i in 0..RECORDS {
        let record = STATE.records.at(i);
        if record.highway == highway_object && !record.ship.is_null() {
            return if is_live(&record) { record.ship } else { Address::NULL };
        }
    }
    Address::NULL
}

/// Select a rider using simulation state only.
pub fn find_player(highway_object: Address) -> Address {
    if highway_object.is_null() {
        return Address::NULL;
    }
    let first = super::c_api::first_ship();
    if !first.is_null() && is_in_highway(first, highway_object) {
        return first;
    }
    let recorded = STATE.lock.with_shared(|| find_record(highway_object));
    if !recorded.is_null() && is_in_highway(recorded, highway_object) {
        return recorded;
    }
    for k in 2..=PLAYER_SLOTS {
        let ship = seated_ship(k);
        if !ship.is_null() && is_in_highway(ship, highway_object) {
            return ship;
        }
    }
    Address::NULL
}
