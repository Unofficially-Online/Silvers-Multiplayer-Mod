//! A highway's record of its player: made at the add slot (129 / 701) when the highway has none, released at the
//! remove slot (130).
use core::sync::atomic::Ordering;

use x4::Address;

use super::records_find::{find_record, is_live};
use super::ships_read::read_id;
use super::state::STATE;
use super::types::{RECORDS, Record};

/// The asked slot ship becomes the highway's player when it has none; true when it is its player.
pub fn set_record(highway_object: Address, ship: Address) -> bool {
    STATE.lock.with_exclusive(|| {
        let recorded = find_record(highway_object);
        if recorded == ship {
            return true;
        }
        if !recorded.is_null() {
            return false;
        }
        let mut free_at = RECORDS;
        for i in 0..RECORDS {
            let record = STATE.records.at(i);
            // This highway's own entry (stale: it has no live record).
            if record.highway == highway_object {
                free_at = i;
                break;
            }
            // Empty, or stale: its ship left.
            if free_at == RECORDS && !is_live(&record) {
                free_at = i;
            }
        }
        if free_at < RECORDS {
            if !STATE.records.at(free_at).ship.is_null() {
                STATE.stale.fetch_add(1, Ordering::SeqCst);
            }
            STATE.records.set_at(free_at, Record { highway: highway_object, ship, id: read_id(ship) });
            STATE.recorded.fetch_add(1, Ordering::SeqCst);
            true
        } else {
            STATE.full.fetch_add(1, Ordering::SeqCst);
            false
        }
    })
}

/// The leaving ship's records of the highway go; true when it was the highway's player.
pub fn clear_record(highway_object: Address, ship: Address) -> bool {
    STATE.lock.with_exclusive(|| {
        let mut was = false;
        for i in 0..RECORDS {
            let record = STATE.records.at(i);
            if record.highway == highway_object && record.ship == ship {
                STATE.records.set_at(i, Record::ZERO);
                was = true;
                STATE.released.fetch_add(1, Ordering::SeqCst);
            }
        }
        was
    })
}
