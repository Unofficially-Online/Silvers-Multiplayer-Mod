//! UI entry and sampling order. Never use the image or cache a pin decision on a refused request.
use x4::data::{sound_instance, sound_manager, x_sfx::global};
use x4::lua::Lua;
use x4::{Address, Cell, Row, float, gate, image};

use super::types::{CLASSES, LIMIT, Voice};
use super::{open_al, output, tree};

/// The pin verdict of this image, cached once a request was accepted.
static PINNED: Cell<Option<bool>> = Cell::new(None);

/// Resolve the optional vector reader only after verifying the required imports.
fn ready() -> bool {
    PINNED.get().unwrap_or_else(|| {
        let ok = open_al::pins(Address::new(image::base() as usize));
        if ok {
            let vector = open_al::GET.get().and_then(|get| open_al::find_vector(Address::new(get as usize)));
            open_al::VECTOR.set(vector);
        }
        PINNED.set(Some(ok));
        ok
    })
}

/// The manager is mandatory. Unavailable counts or volume banks leave zero-filled slots.
fn sample(limit: usize, out: &mut [u8]) -> Option<usize> {
    let manager = image::read_global::<Address>(&sound_manager::global::INSTANCE)?;
    if manager.is_null() {
        return None;
    }
    let mut counts = [0; 2];
    let _ = manager.offset(sound_manager::proposed::PLAYING_COUNTS).read_slice(&mut counts);
    let mut classes = [0.0; CLASSES];
    let blocks =
        [global::SOUND_CLASS_VOLUMES_A, global::SOUND_CLASS_VOLUMES_B, global::SOUND_CLASS_VOLUMES_C];
    for (block, part) in blocks.iter().zip(classes.chunks_exact_mut(7)) {
        let _ = image::address(block.rva).read_slice(part);
    }
    let mut voices = [Voice::EMPTY; LIMIT];
    let table = image::address(sound_instance::global::VTABLE.rva);
    let totals = tree::walk(manager, table, &mut voices[..limit]);
    let n = output::format(&mut Row::begin(out), &totals, &counts, &classes, &voices[..totals.kept]);
    (n > 0).then_some(n as usize)
}

/// Read a whole number of voices between one and 64. Return exactly one string or nil.
pub fn sound_census(lua: &mut Lua) -> i32 {
    let limit = lua.number(1);
    let mut out = [0; LIMIT * 160 + 512];
    if gate::accept_frame_thread()
        && limit.is_finite()
        && (1.0..=LIMIT as f64).contains(&limit)
        && float::floor(limit) == limit
        && ready()
        && let Some(n) = sample(float::to_u32_c(limit) as usize, &mut out)
    {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}
