//! Generated addresses for the cast, lifetime calls and slot check. The C pin table supplies the digests.
use x4::Address;
use x4::data::{bullet, component, event, physics};
use x4::image;

use super::c_api;

/// X4's CastRayClosest has four pointer-sized arguments followed by eleven stack words.
pub type Cast = extern "C" fn(
    Address,
    Address,
    Address,
    Address,
    usize,
    usize,
    usize,
    usize,
    usize,
    usize,
    usize,
    usize,
    usize,
    usize,
    usize,
) -> usize;

/// The entry shared by the simulation cast and both kinds of owner recast.
pub fn original() -> Cast {
    physics::proposed::function::CAST_RAY_CLOSEST.as_c_fn()
}

/// The aligned block containing the call, translated for the running image.
pub fn block() -> Address {
    image::address(bullet::proposed::site::UPDATE_FLIGHT_NEAREST_CAST_BLOCK.rva)
}

/// Test every prefix even when an earlier one failed, then check the Kill method in the bullet vtable.
pub fn check_pins() {
    for i in 0..c_api::pin_count() {
        if c_api::pin_ok(i) == 0 {
            c_api::PINS.set(-1);
        }
    }
    let vtable = image::address(bullet::global::VTABLE.rva);
    let kill = vtable.offset(component::slot::KILL.offset()).read::<Address>();
    if kill != Some(component::function::KILL.entry()) {
        c_api::PINS.set(-1);
    }
}

/// Inject the local impact frame at the sampled simulation time.
pub fn on_hit(bullet: Address, target: Address, info: &[f32; 16], normal: &[f32; 4], now: f64) {
    type OnHit = extern "C" fn(Address, Address, Address, Address, f64);
    let on_hit = bullet::proposed::function::ON_HIT.as_c_fn::<OnHit>();
    on_hit(bullet, target, c_api::address_of(info), c_api::address_of(normal), now);
}

/// Cancel the outstanding bullet event after handling the impact.
pub fn cancel(bullet: Address) {
    let cancel = event::proposed::function::COMPONENT_CANCEL_EVENTS.as_c_fn::<extern "C" fn(Address, u32)>();
    cancel(bullet, event::proposed::KIND_BULLET_CANCEL);
}

/// Use the component Kill implementation verified in the bullet vtable.
pub fn kill(bullet: Address, target: Address, now: f64) {
    type Kill = extern "C" fn(Address, u32, Address, f64);
    component::function::KILL.as_c_fn::<Kill>()(bullet, component::proposed::KILL_REASON_HIT, target, now);
}
