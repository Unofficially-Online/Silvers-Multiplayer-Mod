//! The links from a ship to its navigation controller and pathing agent, read and checked (C:
//! world_nav_address, world_nav_links_read).
use x4::c::Reader;
use x4::data::{component, navigation_agent, navigation_controller, pathing_manager, positional};
use x4::mem::Plain;
use x4::{Address, CText, Cell};

use super::types::Links;

/// The lowest address we take for an object (below it is never a heap object).
const LOWEST_ADDRESS: usize = 0x10000;
/// An object's address is a multiple of 8.
const ALIGNMENT_MASK: usize = 7;
/// The ship's bytes the links read: up to the end of its movement controller pointer.
const OBJECT_SPAN: usize = positional::MOVEMENT_CONTROLLER + size_of::<u64>();
/// The controller's bytes the snapshot reads: up to the end of its parameter switch byte.
const CONTROLLER_SPAN: usize = navigation_controller::PARAMS_ENABLED + size_of::<u8>();
/// The agent's bytes the links read: up to the end of its owner pointer.
const AGENT_SPAN: usize = navigation_agent::COMPONENT + size_of::<u64>();

/// Whether `span` bytes from `at` can be an object: high enough, 8-aligned, not wrapping past the end.
pub fn address_ok(at: Address, span: usize) -> bool {
    let p = at.value();
    p >= LOWEST_ADDRESS && p & ALIGNMENT_MASK == 0 && span <= usize::MAX - p
}

/// C's `reader(at, &field, sizeof field)`: the field is written only when the read succeeds.
pub fn read_field<T: Plain>(reader: Reader, at: Address, field: &mut T) -> bool {
    match reader.read::<T>(at) {
        Some(value) => {
            *field = value;
            true
        }
        None => false,
    }
}

/// Read the ship's links into `links` and check they belong together; `why` names the first check that failed.
pub fn links_read(
    reader: Reader,
    image_base: Address,
    object: Address,
    controller: Address,
    runtime: u64,
    links: &mut Links,
    why: &Cell<CText>,
) -> bool {
    *links = Links::ZERO;
    links.object = object;
    links.controller = controller;
    why.set(CText::of(c"nav_links_incomplete"));
    if !address_ok(object, OBJECT_SPAN)
        || !address_ok(controller, CONTROLLER_SPAN)
        || !read_field(reader, object, &mut links.object_vtable)
        || !read_field(reader, object.offset(component::RUNTIME_ID.offset), &mut links.runtime)
        || !read_field(reader, object.offset(component::ATTENTION.offset), &mut links.attention)
        || !read_field(reader, object.offset(positional::MOVEMENT_CONTROLLER), &mut links.controller)
        || !read_field(reader, controller, &mut links.vtable)
        || !read_field(reader, controller.offset(navigation_controller::OWNER), &mut links.owner)
        || !read_field(reader, controller.offset(navigation_controller::STATE_SLOTS), &mut links.slots)
        || !read_field(
            reader,
            controller.offset(navigation_controller::FORMATION_BANKS.offset),
            &mut links.params,
        )
        || !read_field(reader, controller.offset(navigation_controller::AGENT), &mut links.agent)
        || !read_field(reader, controller.offset(navigation_controller::PROBE), &mut links.commands)
        || !read_field(reader, controller.offset(navigation_controller::TRANSITIONS), &mut links.pending)
    {
        return false;
    }
    why.set(CText::of(c"nav_owner_invalid"));
    if runtime == 0
        || links.runtime != runtime
        || links.controller != controller
        || links.vtable != x4::image::address_in(image_base, navigation_controller::global::VTABLE.rva)
        || links.owner != object
        || !address_ok(links.agent, AGENT_SPAN)
        || links.slots != links.agent.offset(navigation_agent::STATE_BANKS)
        || links.params != links.agent.offset(navigation_agent::FORMATION_BANKS)
        || links.commands != links.agent.offset(navigation_agent::proposed::PROBE)
        || links.pending != links.agent.offset(navigation_agent::TRANSITIONS)
    {
        return false;
    }
    why.set(CText::of(c"nav_links_incomplete"));
    if !read_field(reader, links.agent.offset(navigation_agent::COMPONENT), &mut links.agent_owner)
        || !read_field(
            reader,
            x4::image::address_in(image_base, pathing_manager::global::STATE_BUFFER_INDEX_READ.rva),
            &mut links.read,
        )
        || !read_field(
            reader,
            x4::image::address_in(image_base, pathing_manager::global::STATE_BUFFER_INDEX_WRITE.rva),
            &mut links.write,
        )
    {
        return false;
    }
    why.set(CText::of(c"nav_owner_invalid"));
    if links.agent_owner != object {
        return false;
    }
    why.set(CText::of(c"nav_selector_invalid"));
    links.read <= 1 && links.write <= 1 && links.read + links.write == 1
}
