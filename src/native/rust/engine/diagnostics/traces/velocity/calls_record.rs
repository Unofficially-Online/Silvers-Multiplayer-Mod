//! One SetVelocity call. A failure to record any part never suppresses the original call.
use x4::data::{navigation_controller, pathing_state, thread_state};
use x4::{Address, image, tls};

use super::state::{Record, STATE};
use super::{c_api, trace};

/// The two velocity vectors in the current pathing bank. The bank selector is a plain load.
pub fn velocity_address(controller: Address) -> Option<Address> {
    let index = image::load_value::<u32>(&navigation_controller::proposed::global::BANK_READ);
    if index >= 2 {
        return None;
    }
    let slots = controller.offset(navigation_controller::STATE_SLOTS).read::<usize>()?;
    let bank = Address::new(slots).offset(index as usize * pathing_state::BANK_SIZE as usize);
    Some(bank.offset(pathing_state::proposed::LINEAR_VELOCITY))
}

/// Copy both vectors together, preserving any prefix the guarded read wrote before a fault.
fn read(controller: Address, out: &mut [u32; 8]) -> bool {
    velocity_address(controller).is_some_and(|at| at.read_slice(out))
}

/// Clear a reserved record and take the input and controller state before SetVelocity.
fn before(record: &mut Record, controller: Address, value: Address, caller: Address) {
    *record = Record::default();
    record.source = trace::source(caller);
    if let Some(time) = tls::block_load(thread_state::GAME_TIME) {
        record.time = time;
    } else {
        c_api::failure();
    }
    if !value.read_slice(&mut record.input) || !read(controller, &mut record.before) {
        c_api::failure();
    }
}

/// Observe every controller owner, then trace fixture ships on the UI thread around X4's original.
pub fn observe(controller: Address, value: Address, caller: Address) {
    c_api::observe_owner(controller, navigation_controller::OWNER as u32);
    let original = navigation_controller::function::SET_VELOCITY.as_c_fn::<extern "C" fn(Address, Address)>();
    let Some(actor) = trace::owner(controller, c_api::actor_component, c_api::actor_id) else {
        return original(controller, value);
    };
    let Some(index) = STATE.traces[actor].reserve() else {
        c_api::failure();
        return original(controller, value);
    };
    STATE.traces[actor].write(index, |record| before(record, controller, value, caller));
    original(controller, value);
    if !STATE.traces[actor].write(index, |record| read(controller, &mut record.after)) {
        c_api::failure();
    }
    c_api::count_call();
}
