//! Join records for the state a load omits or rebuilds differently.

pub(super) mod containers_apply;
pub(super) mod containers_restore;
pub(super) mod economy_apply;
pub(super) mod flight_models;
pub(super) mod pool;
pub(super) mod records;
pub(super) mod ship_state;
pub(super) mod views_grav;
pub(super) mod walk;

use x4::Address;
use x4::c::CVar;

use super::c_api::{self, Tables};

/// Keep the first of each run of equal keys after C's qsort.
pub(super) fn unique<T: Copy>(records: &mut [T], order: fn(&T, &T) -> i32) -> u32 {
    let mut keep = 0;
    for i in 0..records.len() {
        if keep == 0 || order(&records[keep - 1], &records[i]) != 0 {
            records[keep] = records[i];
            keep += 1;
        }
    }
    keep as u32
}

/// Increment one C-owned JOIN counter.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// Resolve the joiner's object even when the runtime lookup returns zero.
fn resolve(mine: Tables, key: u64) -> Address {
    c_api::object(c_api::runtime_of(mine, key))
}

/// The object of a keyed ID entry, or null for an unkeyed entry.
fn source(t: Tables, i: u32) -> Address {
    let (runtime, key) = t.id(i);
    if key == 0 { Address::NULL } else { c_api::object(runtime) }
}

/// A non-null address from the join reader.
fn object_at(at: Address) -> Option<Address> {
    c_api::reader().read::<Address>(at).filter(|p| !p.is_null())
}
