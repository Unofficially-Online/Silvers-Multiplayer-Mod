//! The Lua methods gate.cache_prefetch(k) (k: the lookahead in children, 1..15; 0 off; true when it stands so) and
//! gate.cache_prefetch_status() (the CACHE_PREFETCH row).
use x4::Row;
use x4::float::to_i32_c;
use x4::lua::Lua;

use super::c_api::arm;
use super::status_write;
use super::{cache_clean, site_switch};

/// Bytes of the status row.
const STATUS_BYTES: usize = 512;

/// gate.cache_prefetch(k).
pub fn cache_prefetch(lua: &mut Lua) -> i32 {
    let k = lua.number(1);
    let ok = if k == f64::from(super::cache_verify::VERIFY) {
        site_switch::install(super::cache_verify::VERIFY)
    } else if k == f64::from(cache_clean::COUNT) {
        site_switch::install(cache_clean::COUNT)
    } else {
        (0.0..=15.0).contains(&k) && k == f64::from(to_i32_c(k)) && arm(to_i32_c(k) as u32)
    };
    lua.push_flag(ok);
    1
}

/// gate.cache_prefetch_status().
pub fn cache_prefetch_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; STATUS_BYTES];
    let mut row = Row::begin(&mut out);
    status_write::status(&mut row);
    let n = row.finish().min(STATUS_BYTES - 1);
    lua.push_text(&out[..n]);
    1
}
