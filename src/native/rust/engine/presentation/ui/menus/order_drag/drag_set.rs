//! The dragged order: set every frame of a drag (the ship's order by its number, the component and place under
//! the mouse), cleared when the drag is over.
use x4::{Address, Ordering, data};

use super::location_resolve::{component, is_ship};
use super::state::STATE;

/// No order is dragged (odrag_clear).
pub fn clear() {
    STATE.order.store(0, Ordering::SeqCst);
}

/// The ship's order `index` (0 the default order, else its queue's index-th), read guarded; None when absent.
fn order_of(ship: Address, index: u32) -> Option<Address> {
    if index == 0 {
        return ship.offset(data::controllable::DEFAULT_ORDER).read::<Address>();
    }
    let queue = ship.offset(data::controllable::ORDERS);
    let begin = queue.read::<Address>()?;
    let end = queue.offset(8).read::<Address>()?;
    if begin.is_null() || end.value() < begin.value() || (end.value() - begin.value()) / 8 < index as usize {
        return None;
    }
    begin.offset(8 * (index as usize - 1)).read::<Address>()
}

/// The order drawn at that place from now on: true, or false (no such ship, order or component) with nothing
/// drawn elsewhere (odrag_set).
pub fn set(ship: u64, index: u32, at: u64, place: [f32; 3]) -> bool {
    let ship_component = if ship != 0 { component(ship) } else { Address::new(0) };
    clear();
    if STATE.installed.get() == 0
        || ship_component.is_null()
        || at == 0
        || component(at).is_null()
        || !is_ship(ship_component)
    {
        return false;
    }
    let Some(order) = order_of(ship_component, index) else {
        return false;
    };
    if order.is_null() {
        return false;
    }
    let id = match order.offset(data::order::proposed::ID).read::<u64>() {
        Some(id) if id != 0 => id,
        _ => return false,
    };
    STATE.place.set(place);
    STATE.at.store(at, Ordering::SeqCst);
    STATE.order.store(id, Ordering::SeqCst);
    true
}
