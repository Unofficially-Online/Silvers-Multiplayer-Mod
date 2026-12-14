//! Read every source first. An exception anywhere in this loop prevents all portable identity lookups.
use x4::data::{component, image as x4_image};
use x4::guard::{self, Filter};
use x4::{Address, image};

use super::c_api;
use super::types::{CREATED, FOREIGN, NONE, RUNTIME, SAVED};

/// An in-image vtable has a portable 9.00 offset. Foreign vtables share a sentinel.
pub fn rva(pointer: u64) -> u32 {
    image::rva900_in(pointer, x4_image::rva::END).unwrap_or(FOREIGN)
}

/// Commit fields as they are read, so a fault leaves earlier runs and earlier fields intact.
fn read_sources(count: usize) {
    let runs = c_api::runs();
    for index in 0..count {
        let mut run = runs.at(index);
        let source = Address::new(run.source);
        run.klass = if source.is_null() { NONE } else { RUNTIME };
        runs.set_at(index, run);
        run.id = if source.is_null() { 0 } else { source.offset(component::RUNTIME_ID.offset).load_plain() };
        runs.set_at(index, run);
        run.kind = if source.is_null() { FOREIGN } else { rva(source.load_plain()) };
        runs.set_at(index, run);
    }
}

/// Keep runtime IDs without a portable key. Saved and created keys have distinct ranks.
pub fn identify(count: usize) -> bool {
    if guard::catch(Filter::Any, || read_sources(count)).is_err() {
        return false;
    }
    for index in 0..count {
        let mut run = c_api::runs().at(index);
        if run.klass == RUNTIME {
            let mut klass = c_api::KEY_NONE;
            let key = c_api::world_key(run.id, &mut klass);
            if key != 0 {
                run.klass = if klass == c_api::KEY_CREATED { CREATED } else { SAVED };
                run.id = key;
                c_api::runs().set_at(index, run);
            }
        }
    }
    true
}
