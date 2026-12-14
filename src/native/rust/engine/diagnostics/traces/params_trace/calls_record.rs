//! Parameter updates on the gate's UI thread. The RNG pointer belongs to the block seen before the call.
use x4::data::{flight_parameters, navigation_controller, thread_state};
use x4::{Address, tls};

use super::state::{Record, STATE};
use super::{c_api, trace, x4_needs};

/// Identify a destination by its address, even if the loaded buffer pointer itself was null.
fn slot(controller: Address, destination: Address) -> Option<i32> {
    let buffers = Address::new(controller.offset(navigation_controller::AGENT).read::<usize>()?);
    let stride = flight_parameters::proposed::SLOT_SIZE as usize;
    (0..3).find(|&index| destination == buffers.offset(index as usize * stride))
}

/// Clear the reserved record and save the thread's RNG address for the second sample.
fn before(
    record: &mut Record,
    controller: Address,
    dest: Address,
    base: u8,
    caller: Address,
) -> Option<Address> {
    *record = Record::default();
    record.source = trace::source(caller);
    record.base = u32::from(base);
    record.destination = -1;
    if let Some(index) = slot(controller, dest) {
        record.destination = index;
    }
    let slots = tls::slot_array();
    if !slots.is_null() {
        let block = Address::new(slots.load_plain::<usize>());
        if !block.is_null() {
            let rng = block.offset(thread_state::RNG_STATE);
            if !rng.is_null() {
                record.rng_before = rng.load_plain();
                record.time =
                    Address::new(slots.load_plain::<usize>()).offset(thread_state::GAME_TIME).load_plain();
                record.view = Address::new(slots.load_plain::<usize>())
                    .offset(thread_state::VIEW_SELECTOR)
                    .load_plain();
                return Some(rng);
            }
        }
    }
    c_api::failure();
    None
}

/// Keep the values in one guarded read. Only a successful read permits the separate flags read.
fn after(record: &mut Record, dest: Address, rng: Option<Address>) {
    record.rng_after = rng.map_or(0, Address::load_plain);
    if !dest.read_slice(&mut record.values)
        || !dest.offset(flight_parameters::proposed::FLAGS).read_into(&mut record.flags)
    {
        c_api::failure();
    }
}

/// Run the original exactly once, including on non-fixture calls and when the trace is full.
pub fn observe(controller: Address, dest: Address, base: u8, caller: Address) {
    c_api::observe_owner(controller, navigation_controller::OWNER as u32);
    let original = x4_needs::UPDATE_TRAMPOLINE
        .original::<extern "C" fn(Address, Address, u8)>()
        .expect("parameter update trampoline");
    let Some(actor) = trace::owner(controller, c_api::actor_component, c_api::actor_id) else {
        return original(controller, dest, base);
    };
    let Some(index) = STATE.traces[actor].reserve() else {
        c_api::failure();
        return original(controller, dest, base);
    };
    let rng = STATE.traces[actor].write(index, |record| before(record, controller, dest, base, caller));
    original(controller, dest, base);
    STATE.traces[actor].write(index, |record| after(record, dest, rng));
    c_api::count_call();
}
