//! X4 fields and calls used to verify, bind and prepare fixture ships.
use x4::data::{
    agent, component, component_registry, flight_model, gravidar, linear_deceleration_controller, r#macro,
    navigation_controller as nav, positional, ship_small, spline_flight_control_model as spline,
    steering_flight_control_model as steering, thread_state, universe_id,
};
use x4::{Address, image, pin_ok, tls};

use super::c_api::{self as c, Finder};

/// Fixture setup requires exactly the runtime lookup and macro name getter.
pub fn pins() -> bool {
    !c::image_base().is_null()
        && pin_ok(&component_registry::proposed::pin::FIND)
        && pin_ok(&r#macro::proposed::pin::GET_NAME)
}

/// Runtime ID as read independently of the identity table.
pub fn runtime(object: Address) -> Option<u64> {
    object.offset(component::RUNTIME_ID.offset).read()
}

/// Match the ship type, including the image translation for the running build.
pub fn ship(object: Address) -> bool {
    object.read() == Some(image::address(ship_small::global::VTABLE.rva))
}

/// Check the macro type and name getter (slot 18) before reading the string and its terminator.
pub fn macro_matches(object: Address, expected: &[u8]) -> bool {
    let Some(definition) = object.offset(component::MACRO).read::<Address>() else {
        return false;
    };
    if definition.is_null() {
        return false;
    }
    let table = image::address(r#macro::global::VTABLE.rva);
    if definition.read() != Some(table)
        || table.offset(r#macro::slot::NAME.offset()).read()
            != Some(image::address(r#macro::proposed::rva::NAME_GETTER))
    {
        return false;
    }
    let Some(length) = definition.offset(r#macro::NAME_LENGTH).read::<usize>() else {
        return false;
    };
    let mut text = [0u8; 64];
    if length != expected.len() - 1 || length >= text.len() {
        return false;
    }
    let Some(capacity) = definition.offset(r#macro::NAME_CAPACITY).read::<usize>() else {
        return false;
    };
    if capacity < length {
        return false;
    }
    let mut name = definition.offset(r#macro::NAME);
    if capacity >= 16 {
        let Some(pointer) = name.read::<Address>().filter(|v| !v.is_null()) else {
            return false;
        };
        name = pointer;
    }
    let bytes = &mut text[..=length];
    name.read_into(bytes) && bytes == expected
}

/// The actor's controller pointer, including a successfully read null.
pub fn controller(object: Address) -> Address {
    object.offset(positional::MOVEMENT_CONTROLLER)
}

/// Navigation requires the navigation controller's exact table.
pub fn navigation_table() -> Address {
    image::address(nav::global::VTABLE.rva)
}

/// A wreck can use the linear deceleration controller at the joining tick.
pub fn drift_table() -> Address {
    image::address(linear_deceleration_controller::global::VTABLE.rva)
}

/// The object's back-reference in the navigation controller.
pub fn owner(controller: Address) -> Address {
    controller.offset(nav::OWNER)
}

/// The agent slots pointer on the navigation controller.
pub fn slots(controller: Address) -> Address {
    controller.offset(nav::STATE_SLOTS)
}

/// The parameters pointer should be the base of the agent.
pub fn parameters(controller: Address) -> Address {
    controller.offset(nav::AGENT)
}

/// The parameters' owning object.
pub fn agent_owner(parameters: Address) -> Address {
    parameters.offset(nav::proposed::PARAMETERS_OWNER)
}

/// Does subtracting the agent's state offset underflow?
pub fn low(slots: Address) -> bool {
    slots.value() < nav::proposed::SLOTS_FROM_PARAMETERS
}

/// Recover the agent from its state slots.
pub fn agent(slots: Address) -> Address {
    Address::new(slots.value().wrapping_sub(nav::proposed::SLOTS_FROM_PARAMETERS))
}

/// A controller table is reported in the original image's coordinates.
pub fn controller_rva(table: Address) -> u64 {
    if table.value() >= c::image_base().value()
        && image::rva900_of(table) < x4::data::image::rva::END as usize
    {
        image::rva900_of(table) as u64
    } else {
        0
    }
}

/// Current flight model, including a successful null.
pub fn model(agent: Address) -> Option<Address> {
    agent.offset(agent::NAVIGATION_AGENT_FLIGHT_MODEL).read()
}

/// Flight models must be owned by this agent.
pub fn model_owner(model: Address) -> Option<Address> {
    model.offset(flight_model::proposed::OWNER).read()
}

/// Report a flight model table only inside the mapped image.
pub fn model_rva(table: Address) -> Option<u32> {
    (table.value() >= c::image_base().value()
        && table.value() < image::address(x4::data::image::rva::END).value())
    .then(|| image::rva900_of(table) as u32)
}

/// The update entry is fourteen words after the table's start in both supported builds.
fn model_table(entry: u32) -> Address {
    Address::new(image::address(entry).value().wrapping_sub(14 * size_of::<Address>()))
}

/// The saved spline model uses the spline update entry.
pub fn spline_table() -> Address {
    model_table(spline::site::VTABLE_UPDATE.rva)
}

/// The ordinary steering model uses the steering update entry.
pub fn steering_table() -> Address {
    model_table(steering::proposed::global::STEERING_FLIGHT_MODEL_VTABLE_UPDATE.rva)
}

/// The current registry and its runtime lookup, used only at first release.
pub fn registry() -> Finder {
    let map = image::load_global(&universe_id::global::MAP);
    Finder::live(component_registry::proposed::pin::FIND.entry(), map)
}

/// Wait on the gravidar task only when initial radar registration is enabled.
pub fn radar_ready() -> bool {
    c::initial_radar() == 0 || c::radar_wait(image::load_global(&gravidar::global::INSTANCE), 1000) != 0
}

/// Record the attempted thread view and time before re-reading both for the guard.
pub fn valid_time() -> bool {
    let slots = tls::slot_array();
    c::stage(c"tls");
    if slots.is_null() {
        return false;
    }
    if !slots.load_plain::<Address>().is_null() {
        let block = slots.load_plain::<Address>();
        c::attempt_view.set(u32::from(block.offset(thread_state::VIEW_SELECTOR).load_plain::<u8>()));
        c::sample_time(slots.load_plain::<Address>().offset(thread_state::GAME_TIME));
    }
    !slots.load_plain::<Address>().is_null()
        && slots.load_plain::<Address>().offset(thread_state::VIEW_SELECTOR).load_plain::<u8>() == 1
        && slots
            .load_plain::<Address>()
            .offset(thread_state::GAME_TIME)
            .read::<f64>()
            .is_some_and(f64::is_finite)
}

/// Initialize the selected parameter bank only for a new session.
pub fn initialize(i: usize, slots: Address) -> bool {
    let index = image::load_value::<u32>(&nav::proposed::global::BANK_WRITE);
    if index > 1 {
        return false;
    }
    let Some(controller) = controller(c::component(i)).read() else {
        return false;
    };
    let agent = agent(slots);
    if c::agent_matches(i as u32, agent) == 0 {
        return false;
    }
    let destination = agent.offset(index as usize * agent::proposed::FLIGHT_PARAMETER_SLOT_SIZE as usize);
    c::initialize(nav::proposed::function::UPDATE_ENGINE_PARAMETERS.entry(), i, controller, destination)
}
