//! Resolve portable identity keys on the reading thread. Writers can wrap either ring independently.
use x4::Row;

use super::c_api as c;
use super::types::{GENERATE, GEOMETRY_ROWS, KEY_NONE, NAME, REQUEST_ROWS};

/// The watch omits absent owners and listeners from the world's identity lookup.
fn optional_key(id: u64) -> (u64, u32) {
    let mut class = KEY_NONE;
    let key = if id == 0 { 0 } else { c::world_key(id, &mut class) };
    (key, class)
}

/// An overwritten row retains only its absolute index and an eviction marker.
fn evicted(row: &mut Row<'_>, index: u64) -> i32 {
    row.u64("index", index);
    row.text("evicted", "1");
    row.end()
}

/// Report the request box, listener and all eight return sites.
pub fn request(index: u64, out: &mut [u8]) -> i32 {
    let count = c::request_count();
    let mut row = Row::begin(out);
    if !c::has_requests() || index as i64 >= count {
        return 0;
    }
    if count > REQUEST_ROWS as i64 && index < count as u64 - REQUEST_ROWS {
        return evicted(&mut row, index);
    }
    let r = c::request_at((index % REQUEST_ROWS) as usize);
    let (key, class) = optional_key(r.owner);
    let (listener, listener_class) = optional_key(r.listener_id);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.uint("thread", r.thread);
    row.uint("scope", r.scope);
    row.hex64("key", key);
    row.uint("klass", class);
    row.key("box");
    for (i, value) in r.area.into_iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_fixed(f64::from(value), 3);
    }
    row.hex("site", r.site);
    row.hex("listener", r.listener_class);
    row.hex64("lkey", listener);
    row.uint("lklass", listener_class);
    row.key("frames");
    for (i, frame) in r.frames.into_iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex(frame);
    }
    row.end()
}

/// Format a geometry including its source pose and the live and cached child counts.
pub fn geometry(index: u64, out: &mut [u8]) -> i32 {
    let count = c::geometry_count();
    let mut row = Row::begin(out);
    if !c::has_geometries() || index as i64 >= count {
        return 0;
    }
    if count > GEOMETRY_ROWS as i64 && index < count as u64 - GEOMETRY_ROWS {
        return evicted(&mut row, index);
    }
    let r = c::geometry_at((index % GEOMETRY_ROWS) as usize);
    let mut class = KEY_NONE;
    let key = c::world_key(r.id, &mut class);
    let (owner, owner_class) = optional_key(r.owner);
    let mut name = r.name.map(|ch| ch as u8);
    name[NAME - 1] = 0;
    let end = name.iter().position(|&ch| ch == 0).unwrap_or(NAME);
    row.u64("index", index);
    row.u64("take", r.take);
    row.text("kind", if r.build_kind == GENERATE { "generate" } else { "regenerate" });
    row.hex64("key", key);
    row.uint("klass", class);
    row.key("i").append_uint(r.index).append_text("/").append_uint(r.count);
    row.uint("gkind", r.kind);
    row.hex64("owner", owner);
    row.uint("oklass", owner_class);
    row.hex("oclass", r.owner_class);
    row.uint("children", r.children);
    row.int("live", r.live_children as i32);
    let source = match r.source {
        n if n == u32::from(super::types::BANK) => "bank",
        n if n == u32::from(super::types::OWN) => "own",
        _ => "-",
    };
    row.text("src", source);
    row.fixed("pose_diff", f64::from(r.pose_diff), 5);
    row.fixed("link_diff", f64::from(r.link_diff), 5);
    row.hex64("hash", r.hash);
    row.chars("name", if end == 0 { b"-" } else { &name[..end] });
    row.end()
}
