//! The builder's parts collector can replay the join's snapshot, wait for it or use live inputs.
use x4::c::Opaque;
use x4::data::{component, object_nav_octree_builder as builder, thread_state};
use x4::{Address, os};

use super::types::{CAPTURED, PENDING, Part, Snapshot};
use super::{c_api as c, snapshots_capture, snapshots_track, x4_needs};

/// The builder's original parts collector, or its replacement in the C test.
pub type Collector = extern "C" fn(Opaque);
/// Grow the vector and append the part and its transform.
pub type Append = extern "C" fn(Opaque, Opaque, Opaque, Opaque);

/// Decision made while holding the octree lock.
enum Source {
    /// Captured parts have already been copied.
    Snapshot,
    /// Recheck the pending snapshot after waiting for the join.
    Wait,
    /// Fall back to the original collector.
    Live,
}

/// Guard the object and ID reads separately, then sample the trigger-parts flag directly.
fn request(builder: Address) -> Option<u64> {
    let object = Address::new(c::count(builder.offset(builder::proposed::OBJECT))? as usize);
    if object.is_null() {
        return None;
    }
    let id = c::count(object.offset(component::RUNTIME_ID.offset))?;
    if id == 0 {
        return None;
    }
    let flag = builder.offset(builder::WITH_TRIGGER_PARTS).load_plain::<u8>();
    Some(id.wrapping_mul(2) | u64::from(flag & 1))
}

/// Restore the bounds and reload both vector pointers after each possible reallocation.
fn replay(builder: Address, item: Snapshot, append: Option<Append>) {
    builder.offset(builder::BOUNDS).store_plain(item.bounds);
    let vector = builder.offset(builder::PARTS);
    let limit = builder.offset(builder::PARTS_END);
    for index in 0..item.count {
        let entry = item.parts.offset(index as usize * size_of::<Part>());
        let end = limit.load_plain::<Address>();
        let capacity = builder.offset(builder::PARTS_CAPACITY).load_plain::<Address>();
        if end == capacity {
            let transform = x4_needs::part_transform(entry);
            append.expect("parts append")(
                Opaque::of_value(vector.value()),
                Opaque::of_value(end.value()),
                Opaque::of_value(entry.value()),
                Opaque::of_value(transform.value()),
            );
        } else {
            end.store_plain(entry.load_plain::<Part>());
            limit.store_plain(end.offset(size_of::<Part>()));
        }
    }
}

/// The main thread never waits for its own join. Keep the lock across any vector growth.
fn choose(key: u64, main: bool, builder: Address, append: Option<Append>) -> Source {
    let Some(slot) = snapshots_track::find(key) else {
        return Source::Live;
    };
    let item = slot.get();
    match item.state {
        CAPTURED => {
            replay(builder, item, append);
            c::add_used();
            c::set_tls_snapshot(1);
            Source::Snapshot
        }
        PENDING if !main && c::installed() != 0 && c::read_failures() == 0 => {
            c::add_wait();
            Source::Wait
        }
        _ => Source::Live,
    }
}

/// Builder slot 1, collect parts. Record the worker's view even for a request that will use live inputs.
pub fn fill(original: Option<Collector>, append: Option<Append>, builder: Address) {
    c::set_tls_snapshot(0);
    let live = || original.expect("parts collector")(Opaque::of_value(builder.value()));
    if c::snapshot() == 0 || c::lock_ready() == 0 || c::installed() == 0 {
        live();
        return;
    }
    let main = os::thread_id() == c::main_thread();
    let block = snapshots_capture::thread_block();
    if !main && !block.is_null() {
        c::exchange_view(block.offset(thread_state::VIEW_SELECTOR).load_plain());
    }
    if let Some(key) = request(builder) {
        loop {
            match c::locked(|| choose(key, main, builder, append)) {
                Source::Snapshot => return,
                Source::Wait => c::wait_for_snapshot(),
                Source::Live => break,
            }
        }
    }
    c::add_live();
    live();
}

/// Supply the original collector and append functions saved when the vtable was patched.
pub fn dispatch(builder: Opaque) {
    fill(c::collector().as_c_fn(), c::append().as_c_fn(), Address::new(builder.value()));
}
