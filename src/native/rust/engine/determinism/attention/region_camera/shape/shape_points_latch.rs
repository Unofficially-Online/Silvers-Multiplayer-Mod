//! The view points' latch for the next frame's refresh intervals (C's rc_shape_latch; rc_frame's slot 6, the frame
//! thread): the latched view points whose runtime ID still matches, with their Sector and Cluster and the hybrid
//! owner's own index; without one, the player object's class-0x49 ancestor (or the player object). Readers on other
//! threads see count 0 while the latch writes (the "far" answer), then the count after a full barrier.
use core::sync::atomic::fence;

use x4::c::Opaque;
use x4::data::{class_id, component, universe};
use x4::{Address, Ordering};

use super::super::ancestors_find::ancestor;
use super::super::c_api::{hybrid_view_index, view_count, view_id, view_latched, view_point_object};
use super::super::state::STATE;
use super::super::types::{PLAYER_IN_UNIVERSE, STANDINS};

/// The player object's ship-level ancestor class the latch falls back to (no fact names 0x49).
const CLASS_PLAYER_SHIP: u32 = 0x49;

/// Latch the view points for the next frame (count 0 first, the points, own, a barrier, then the count).
pub fn latch() {
    STATE.shape_count.swap(0, Ordering::SeqCst);
    let mut n: i32 = 0;
    let mut own: i32 = -1;
    let mut i: u32 = 0;
    while view_latched() != 0 && i < view_count() && (i as usize) < STANDINS {
        let point = view_point_object(i);
        let live = !point.is_null()
            && matches!(point.offset(component::RUNTIME_ID.offset).read::<u64>(), Some(id) if id == view_id(i));
        if live {
            if i as i32 == hybrid_view_index() {
                own = n;
            }
            put(n as usize, point);
            n += 1;
        }
        i += 1;
    }
    if n == 0
        && let Some(ship) = player_ship()
    {
        put(0, ship);
        n = 1;
    }
    STATE.shape_own.swap(own, Ordering::SeqCst);
    fence(Ordering::SeqCst); // C's MemoryBarrier before the count
    STATE.shape_count.swap(n, Ordering::SeqCst);
}

/// Point `n` with its Sector and Cluster.
fn put(n: usize, point: Address) {
    STATE.shape_points.set_at(n, Opaque::of_value(point.value()));
    STATE.shape_sectors.set_at(n, Opaque::of_value(ancestor(point, component::CLASS_SECTOR).value()));
    STATE.shape_clusters.set_at(n, Opaque::of_value(ancestor(point, class_id::proposed::CLUSTER).value()));
}

/// The player object's class-0x49 ancestor, else the player object; None without a player or a readable parent
/// word (g_Universe by a plain load as C's; the player and its parent by guarded reads).
fn player_ship() -> Option<Address> {
    let universe = x4::image::load_global(&universe::global::INSTANCE);
    let player = if universe.is_null() {
        Address::NULL
    } else {
        Address::new(universe.offset(PLAYER_IN_UNIVERSE).read::<usize>().unwrap_or(0))
    };
    if player.is_null() {
        return None;
    }
    let parent = Address::new(player.offset(component::PARENT.offset).read::<usize>()?);
    let ship = if parent.is_null() { Address::NULL } else { ancestor(parent, CLASS_PLAYER_SHIP) };
    Some(if ship.is_null() { player } else { ship })
}
