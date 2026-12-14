//! Real X4 entries for the join callback table. The C-visible slots initially point at these Rust
//! implementations through c_api. A test can replace one slot without changing any other entry.

use x4::Address;
use x4::data::{self, component, event_source, gravidar, state_listener, zone};
use x4::facts::Slot;
use x4::image;
use x4::sync::X4Lock;

use super::animation_capture::ANIL_COCKPIT_VT;
use super::c_api::{image_start, reader};
use super::capture::economy_apply;
use super::events_capture::ANIT_FENCE_VT;
use super::x4_needs;

/// The unguarded virtual calls use the live object's vtable just as X4 does.
fn live<F: x4::facts::CFn>(object: Address, slot: Slot) -> F {
    let table = object.load_plain::<Address>();
    table.offset(slot.offset()).load_plain::<Address>().as_c_fn().expect("live vtable entry")
}

/// Unregister the previous animation listener before changing the control unit's state.
pub fn set_state(owner: Address, unit: Address, state: Address) {
    let drop: extern "C" fn(Address, Address) = event_source::proposed::function::DROP_LISTENER.as_c_fn();
    drop(owner, unit.offset(x4_needs::UNIT_LISTENER));
    let set: extern "C" fn(Address, Address, i32) =
        data::animation_controller::proposed::function::SET_STATE.as_c_fn();
    set(unit, state, 1);
}

/// Append a copy of the stage pointer to the sequence queue.
pub fn push_stage(sequence: Address, mut stage: usize) {
    let push: extern "C" fn(Address, &mut usize) =
        x4::call::function(&data::small_vector::proposed::function::PUSH_BACK);
    push(sequence.offset(data::animation_timeline::proposed::STAGES), &mut stage);
}

/// Construct in X4's allocation and keep that address regardless of what the constructor returns.
fn listener(cockpit: bool, target: Address, flag: u32) -> Address {
    let p = economy_apply::allocate(state_listener::proposed::SIZE as usize);
    if !p.is_null() {
        let construct: extern "C" fn(Address, Address, u8) -> Address = if cockpit {
            data::cockpit_state_listener::proposed::function::CONSTRUCT.as_c_fn()
        } else {
            data::docking_bay_fence_state_listener::proposed::function::CONSTRUCT.as_c_fn()
        };
        construct(p, target, flag as u8);
    }
    p
}

/// ANIL treats a non-cockpit class as a fence and reports success once it has called AddListener.
pub fn attach_listener(unit: Address, class: u32, target: Address, flag: u32) -> bool {
    let p = listener(class == ANIL_COCKPIT_VT, target, flag);
    if p.is_null() {
        return false;
    }
    let add: extern "C" fn(Address, Address) -> u8 =
        data::sequence_control_unit::proposed::function::ADD_LISTENER.as_c_fn();
    add(unit, p);
    true
}

/// ANIT instead treats every non-fence class as a cockpit listener.
pub fn tick_listener(class: u32, target: Address, flag: u32) -> Address {
    listener(class != ANIT_FENCE_VT, target, flag)
}

/// Release an event or a listener through its deleting destructor.
pub fn destroy(object: Address, slot: Slot) {
    let delete: extern "C" fn(Address, i32) = live(object, slot);
    delete(object, 1);
}

/// Read the key the listener waits for only if its virtual getter supplies a pointer.
pub fn listener_key(listener: Address) -> u64 {
    let key: extern "C" fn(Address) -> Address = live(listener, state_listener::proposed::slot::STATE_KEY);
    let p = key(listener);
    if p.is_null() { 0 } else { reader().read(p).unwrap_or(0) }
}

/// Use the default event name unless both the template and its named object are available.
fn tick_name(sequence: Address) -> Address {
    let template = sequence.offset(data::animation_sequence::proposed::TEMPLATE);
    let named = reader()
        .read::<Address>(template)
        .filter(|p| !p.is_null())
        .and_then(|p| reader().read::<Address>(p.offset(data::animation_template::proposed::NAMED_OBJECT)));
    if let Some(object) = named.filter(|p| !p.is_null()) {
        let name: extern "C" fn(Address) -> Address = live(object, x4_needs::TEMPLATE_NAME);
        name(object)
    } else {
        image::address(data::animation_ticked_event::global::DEFAULT_NAME.rva)
    }
}

/// Copy the name's leading word before asking X4 to construct its string.
pub fn name_tick(sequence: Address, event: Address) {
    let name = tick_name(sequence);
    let field = event.offset(data::animation_ticked_event::NAME);
    field.store_plain(name.load_plain::<u64>());
    let copy: extern "C" fn(Address, Address) =
        data::std_string::proposed::function::COPY_CONSTRUCT.as_c_fn();
    copy(field.offset(size_of::<u64>()), name.offset(size_of::<u64>()));
}

/// The state the component currently has or the state it requires at this level.
pub fn attention_flag(object: Address, level: u32, need: bool) -> u8 {
    let slot = if need { component::slot::ATTENTION_STATE_NEEDED } else { component::slot::ATTENTION_STATE };
    let read: extern "C" fn(Address, u32, u32) -> u8 = live(object, slot);
    read(object, level, 0)
}

/// Compute the object's own attention level before a level-one request.
pub fn compute_attention(object: Address) -> u32 {
    let compute: extern "C" fn(Address) -> u32 = live(object, component::slot::COMPUTE_ATTENTION);
    compute(object)
}

/// Enter the requested attention level through the component's normal handler.
pub fn set_attention(object: Address, level: u32) {
    let set: extern "C" fn(Address, u32) = component::function::SET_ATTENTION.as_c_fn();
    set(object, level);
}

/// The watch accepts an address only inside the mapped image.
fn in_image(p: Address) -> bool {
    p.value() >= image_start() && image::rva900_of(p) < image::IMAGE_SPAN as usize
}

/// Only a component with a readable in-image vtable may receive a cache specification.
pub fn engine_component(object: Address) -> bool {
    !object.is_null() && reader().read::<Address>(object).is_some_and(in_image)
}

/// Check the ancestor's class with the watch's two guarded reads and its distinct unavailable result.
pub fn is_class(object: Address, class: u32) -> i32 {
    if object.is_null() {
        return -1;
    }
    let Some(table) = reader().read::<Address>(object).filter(|p| !p.is_null()) else {
        return -1;
    };
    let entry = table.offset(component::slot::IS_CLASS.offset());
    let Some(code) = reader().read::<Address>(entry).filter(|p| in_image(*p)) else {
        return -1;
    };
    let check: extern "C" fn(Address, i32) -> u8 = code.as_c_fn().expect("class predicate");
    i32::from(check(object, class as i32) != 0)
}

/// Pass the specification's flags by local copy and always start the interval at positive zero.
pub fn add_spec(object: Address, kind: u32, flags: u32, class: u32) {
    let add: extern "C" fn(Address, i32, &u32, i32, f64) =
        x4::call::function(&component::function::ADD_CACHE_SPECIFICATION);
    add(object, kind as i32, &flags, class as i32, 0.0);
}

/// Use the game's current import cell for each zone lock operation, ignoring a failed read or null cell.
pub fn zone_lock(enter: bool) {
    let cell = if enter {
        data::image::global::IMPORT_ENTER_CRITICAL_SECTION
    } else {
        data::pathing_manager::global::ORDER_UNLOCK_IMPORT
    };
    if let Some(code) = reader().read::<Address>(image::address(cell.rva))
        && let Some(lock) = code.as_c_fn::<extern "C" fn(Address)>()
    {
        lock(image::address(zone::global::REFERENCE_LOCK.rva));
    }
}

/// Add one reference to the zone through X4.
pub fn add_zone(zone: Address) {
    let add: extern "C" fn(Address, u8) = zone::proposed::function::REFERENCE_ADD.as_c_fn();
    add(zone, 0);
}

/// Start the NPC's animation state from its character.
pub fn start_animation(npc: Address) {
    let start: extern "C" fn(Address) = data::npc::proposed::function::START_ANIMATION.as_c_fn();
    start(npc);
}

/// Enter or leave one X4 critical section. The radar and queue have independent override slots.
pub fn radar_lock(cs: Address, enter: bool) {
    let lock = X4Lock::at(cs);
    if enter {
        lock.enter();
    } else {
        lock.leave();
    }
}

/// Look up a radar unit in the worker by runtime ID.
pub fn radar_lookup(worker: Address, runtime: u64) -> Address {
    let find: extern "C" fn(Address, u64) -> Address = gravidar::function::FIND_UNIT.as_c_fn();
    find(worker, runtime)
}

/// Create a passive unit only when the admission requests one.
pub fn radar_passive(worker: Address, object: Address) -> Address {
    let new_unit: extern "C" fn(Address, Address) -> Address =
        gravidar::proposed::function::NEW_PASSIVE_UNIT.as_c_fn();
    new_unit(worker, object)
}

/// Post a deferred event at the captured time without changing its bits.
pub fn defer(listener: Address, event: Address, time: f64) {
    let post: extern "C" fn(Address, Address, f64) = event_source::function::POST_EVENT_DEFERRED.as_c_fn();
    post(listener, event, time);
}
