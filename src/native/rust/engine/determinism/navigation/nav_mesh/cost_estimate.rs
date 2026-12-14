//! Estimate background work from the gathered parts and the X and Z extents of the tile grid.
use x4::Address;
use x4::data::{nav_config, nav_mesh_gather, vector};
use x4::float::to_u64_c;

use super::types::REGENERATE;
use super::{c_api as c, x4_needs};

/// Both rounded spans must be usable before either contributes a tile count.
fn grid(extent: [f32; 4], cells: i32, size: f32) -> (u64, u64) {
    let [x, _, z, _] = extent;
    if cells > 0 && size > 0.0 && x.is_finite() && z.is_finite() && x >= 0.0 && z >= 0.0 {
        let width = 2.0 * x / size + 0.5;
        let depth = 2.0 * z / size + 0.5;
        if width < 1e8 && depth < 1e8 {
            let tiles = |span: f32| to_u64_c(f64::from(span)).div_ceil(cells as u64);
            return (tiles(width), tiles(depth));
        }
    }
    (0, 0)
}

/// Include the two edge tiles. A zero grid dimension leaves this box's estimate uncapped.
fn axis(span: f32, limit: u64) -> u64 {
    let count = if span < 1e6 { to_u64_c(f64::from(span)).wrapping_add(2) } else { limit };
    if limit != 0 { count.min(limit) } else { count }
}

/// Bound a rebuild by the sum of its constituent boxes, including when the full grid is unknown.
fn tiles(cells: i32, size: f32, extent: [f32; 4]) -> u64 {
    let (tx, tz) = grid(extent, cells, size);
    let total = tx * tz;
    if c::build_kind.get() == REGENERATE && c::members.get() != 0 && cells > 0 && size > 0.0 {
        let tile_width = cells as f32 * size;
        let mut sum = 0u64;
        for member in 0..c::members.get() {
            let x = (c::high(member, 0) - c::low(member, 0)) / tile_width;
            let z = (c::high(member, 1) - c::low(member, 1)) / tile_width;
            sum = sum.wrapping_add(axis(x, tx).wrapping_mul(axis(z, tz)));
        }
        if sum < total || total == 0 {
            return sum;
        }
    }
    total
}

/// Saturate the pair cost in tile order, then by geometry count, before adding it to the estimate.
fn cost(parts: u64, tiles: u64) -> u64 {
    let m = c::model.get();
    let pair = u64::from(m.pair_us).saturating_mul(tiles).saturating_mul(parts);
    u64::from(m.base_us)
        .saturating_add(u64::from(m.geom_us).saturating_mul(parts))
        .saturating_add(u64::from(m.tile_us).saturating_mul(tiles))
        .saturating_add(pair)
}

/// Store geometry count before sampling bounds and configuration, then publish tiles and cost.
pub fn estimate(list: Address, bounds: Address, config: Address) {
    let begin = list.load_plain::<u64>();
    let end = list.offset(vector::END).load_plain::<u64>();
    c::geoms.set(end.saturating_sub(begin) / u64::from(nav_mesh_gather::PART_SIZE));
    let extent = bounds.load_plain::<[f32; 4]>();
    let cells = x4_needs::tile_cells(config);
    let size = config.offset(nav_config::proposed::CELL_SIZE).load_plain();
    let count = tiles(cells, size, extent);
    c::tiles_est.set(count);
    c::estimate_us.set(cost(c::geoms.get(), count));
}

/// Compute K under the worker lock. Save-window and cheap builds finish during the current join.
pub fn delay() -> u64 {
    if c::win_on.get() != 0 && c::take.get() >= c::win_from.get() && c::take.get() <= c::win_until.get() {
        return 0;
    }
    let m = c::model.get();
    if c::estimate_us.get() <= u64::from(m.sync_us) {
        return 0;
    }
    let tick_us = if c::tick_hz() == 0 { 16667 } else { 1000000 / c::tick_hz() };
    let scaled = c::estimate_us.get().saturating_mul(u64::from(m.safety_pct)) / 100;
    scaled.div_ceil(u64::from(tick_us)).max(u64::from(m.kmin)).min(u64::from(m.kmax))
}
