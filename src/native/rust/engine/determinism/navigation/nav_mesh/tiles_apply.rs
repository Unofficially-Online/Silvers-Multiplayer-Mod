//! Keep rebuilt tile buffers until release, then replace them on the helper currently in the cache.
use x4::Address;
use x4::c::Opaque;
use x4::data::{detour_nav_mesh, nav_helper, nav_mesh_cache, recast_config, x4_tree_node};
use x4::sync::X4Lock;

use super::{c_api as c, timing, x4_needs};

/// A merged rebuild includes a one-tile margin around each member box in X and Z.
pub fn wanted(config: Address) -> bool {
    if c::members.get() <= 1 || config.is_null() {
        return true;
    }
    let min = config.offset(recast_config::proposed::BMIN).load_plain::<[f32; 3]>();
    let max = config.offset(recast_config::BMAX).load_plain::<[f32; 3]>();
    let width = x4_needs::recast_width(config);
    if width <= 0.0 || !width.is_finite() {
        return true;
    }
    (0..c::members.get()).any(|i| {
        max[0] >= c::low(i, 0) - width
            && min[0] <= c::high(i, 0) + width
            && max[2] >= c::low(i, 1) - width
            && min[2] <= c::high(i, 1) + width
    })
}

/// Grow in the same heap as the native builder. A refused growth leaves ownership with the caller.
fn reserve() -> bool {
    if c::held_count.get() == c::held_capacity.get() {
        let old = c::held_capacity.get();
        let capacity = if old == 0 { 64 } else { old.wrapping_mul(2) };
        if !c::reserve_tiles(capacity) {
            c::fail(c"tiles");
            return false;
        }
        c::held_capacity.set(capacity);
    }
    true
}

/// On the first tile count the preparation time, even if this tile falls in a gap.
pub fn make(request: c::TileRequest, rebuild: bool) -> Opaque {
    if c::active.get() == 0 {
        return request.build();
    }
    if c::tiled.get() == 0 {
        c::tiled.set(1);
        if c::gather_end.get() != 0 {
            c::prep_us.set(timing::since(c::gather_end.get()));
        }
    }
    if rebuild && c::background.get() != 0 && !wanted(request.config()) {
        c::skipped_tiles.set(c::skipped_tiles.get().wrapping_add(1));
        return Opaque::NULL;
    }
    let data = request.build();
    c::tiles.set(c::tiles.get().wrapping_add(1));
    if !rebuild || c::background.get() == 0 || data.is_null() || c::snapped.get() == 0 || !reserve() {
        return data;
    }
    let index = c::held_count.get();
    c::held_count.set(index.wrapping_add(1));
    request.hold(index, data);
    c::kept.set(c::kept.get().wrapping_add(1));
    Opaque::NULL
}

/// Lower bound in the locked map. Only an exact match yields a record.
fn find(cache: Address, id: u64) -> Address {
    X4Lock::at(cache.offset(nav_mesh_cache::HELPERS_LOCK)).plain(|| {
        let head = cache.offset(nav_mesh_cache::HELPERS);
        let mut node = head.offset(x4_tree_node::LEFT).load_plain::<Address>();
        let mut best = head;
        while !node.is_null() {
            if node.offset(x4_tree_node::KEY).load_plain::<u64>() < id {
                node = node.offset(x4_tree_node::RIGHT).load_plain();
            } else {
                best = node;
                node = node.offset(x4_tree_node::LEFT).load_plain();
            }
        }
        if best != head && best.offset(x4_tree_node::KEY).load_plain::<u64>() <= id {
            best.offset(x4_tree_node::VALUE).load_plain()
        } else {
            Address::NULL
        }
    })
}

/// Remove the old reference first. An unsuccessful add leaves the new buffer ours to free.
fn replace(mesh: Opaque, i: u32) {
    let old = c::tile_ref(mesh, c::tile_x(i), c::tile_z(i));
    c::remove_tile(mesh, old);
    if c::add_tile(mesh, c::tile_data(i), c::tile_size(i)) & detour_nav_mesh::proposed::STATUS_FAILURE != 0 {
        c::free_tile(c::tile_data(i));
        c::tiles_failed.set(c::tiles_failed.get().wrapping_add(1));
    } else {
        c::tiles_swapped.set(c::tiles_swapped.get().wrapping_add(1));
    }
}

/// Release the map lock before reading the mesh. The record lock covers only the swap loop.
pub fn swap() {
    if c::held_count.get() == 0 {
        return;
    }
    let record = if c::build_cache.get().is_null() {
        Address::NULL
    } else {
        find(c::build_cache.get(), c::build_id.get())
    };
    let mesh = if record.is_null() { Opaque::NULL } else { Opaque::of_value(record.load_plain()) };
    if mesh.is_null() {
        discard();
    } else {
        X4Lock::at(record.offset(nav_helper::proposed::LOCK)).plain(|| {
            let mut i = 0;
            while i < c::held_count.get() {
                replace(mesh, i);
                i += 1;
            }
        });
    }
    c::held_count.set(0);
}

/// Free all delayed tiles when there is no current record or the event never ran.
pub fn discard() {
    let mut i = 0;
    while i < c::held_count.get() {
        c::free_tile(c::tile_data(i));
        i += 1;
    }
    c::tiles_dropped.set(c::tiles_dropped.get().wrapping_add(u64::from(c::held_count.get())));
}
