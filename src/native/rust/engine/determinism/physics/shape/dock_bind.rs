//! The docking fixture binds a DockArea under its anchor, once per slot (C's shape_bind_dock).
use x4::data::{component, dock_area};
use x4::{Address, image};

use super::state::STATE;
use super::types::ANCHOR_DEPTH;

/// The runtime ID at the object, when readable and not 0.
fn runtime_id(object: Address) -> Option<u64> {
    object.offset(component::RUNTIME_ID.offset).read::<u64>().filter(|&id| id != 0)
}

/// The object's parent in the universe tree; None when unreadable or NULL (C's x4_component_read_parent_at).
fn parent_of(object: Address) -> Option<Address> {
    object.component()?.parent().map(Address::of)
}

/// `anchor` lies at most ANCHOR_DEPTH steps up `object`'s parent chain.
fn under_anchor(object: Address, anchor: Address) -> bool {
    let mut parent = object;
    let mut depth = 0;
    while depth < ANCHOR_DEPTH && parent != anchor {
        let Some(next) = parent_of(parent) else {
            return false;
        };
        parent = next;
        depth += 1;
    }
    parent == anchor
}

/// Bind slot `slot` (1 or 2) to the DockArea `object` under `anchor`; true when bound now or already so.
/// The other slot's dock or anchor, another DockArea for a bound slot or anything unreadable is refused.
pub fn dock_bind(slot: u32, anchor: Address, object: Address) -> bool {
    if !(1..=2).contains(&slot) || anchor.is_null() || object.is_null() || anchor == object {
        return false;
    }
    if object.read::<Address>() != Some(image::address(dock_area::global::VTABLE.rva)) {
        return false;
    }
    let Some(id) = runtime_id(object) else {
        return false;
    };
    let Some(anchor_id) = runtime_id(anchor) else {
        return false;
    };
    let i = slot as usize - 1;
    if !under_anchor(object, anchor)
        || STATE.dock_objects.at(1 - i) == object
        || STATE.dock_anchors.at(1 - i) == anchor
    {
        return false;
    }
    if !STATE.dock_objects.at(i).is_null() {
        return STATE.dock_objects.at(i) == object
            && STATE.dock_ids.at(i) == id
            && STATE.dock_anchors.at(i) == anchor
            && STATE.dock_anchor_ids.at(i) == anchor_id;
    }
    STATE.dock_objects.set_at(i, object);
    STATE.dock_ids.set_at(i, id);
    STATE.dock_anchors.set_at(i, anchor);
    STATE.dock_anchor_ids.set_at(i, anchor_id);
    STATE.dock_registered.bump();
    true
}
