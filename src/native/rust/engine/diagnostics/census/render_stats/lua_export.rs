//! The render probe checks the UI thread and the requested range before touching the image.
use x4::data::render_statistics::global::BLOCK;
use x4::data::render_statistics::proposed::WORDS;
use x4::lua::Lua;
use x4::{Address, Cell, float, gate, image};

use super::{pins_check, words_write};

/// Only the UI thread asks. Keep refusals as well as successful checks for the life of the gate.
static PINNED: Cell<Option<bool>> = Cell::new(None);

/// Validate the two indices before narrowing either number or consulting the pin cache.
fn range(first: f64, count: f64) -> Option<(usize, usize)> {
    if !first.is_finite()
        || !count.is_finite()
        || first < 0.0
        || count < 1.0
        || float::floor(first) != first
        || float::floor(count) != count
        || first + count > f64::from(WORDS)
    {
        return None;
    }
    Some((float::to_u32_c(first) as usize, float::to_u32_c(count) as usize))
}

/// Map the base of the block once, then read exactly the requested consecutive words with one guard.
fn sample(first: f64, count: f64, out: &mut [u8]) -> Option<usize> {
    if !gate::accept_frame_thread() {
        return None;
    }
    let (first, count) = range(first, count)?;
    let ready = PINNED.get().unwrap_or_else(|| {
        let ok = pins_check::pins(Address::new(image::base() as usize));
        PINNED.set(Some(ok));
        ok
    });
    if !ready {
        return None;
    }
    let mut words = [0u32; WORDS as usize];
    let start = image::address(BLOCK.rva).offset(first * size_of::<u32>());
    if !start.read_slice(&mut words[..count]) {
        return None;
    }
    words_write::format(&words[..count], out)
}

/// Return exactly one string or nil, reading both Lua arguments even on a refused thread.
pub fn render_stats(lua: &mut Lua) -> i32 {
    let first = lua.number(1);
    let count = lua.number(2);
    let mut out = [0u8; WORDS as usize * 9 + 1];
    match sample(first, count, &mut out) {
        Some(n) => lua.push_text(&out[..n]),
        None => lua.push_nil(),
    }
    1
}
