//! The keyed draw (C's erng_frame, erng_run and erng_draw): the refresh delay's draw seeded by (tick, the ship's
//! portable key), at the snapshot load by (0, key) on the load's stream; the thread's word is neither read for the
//! draw nor advanced. Any other frame keeps X4's draw on the thread's word.
use x4::c::Word;
use x4::data::{component, random};
use x4::{Address, gate, lockstep};

use super::c_api::{self, DrawFn};
use super::state::{STATE, bump};
use super::types::{DOMAIN, KEY_NONE, LOAD_STREAM, PHASE_ADMITTED, PHASE_LOADING};

/// The frame of a keyed draw as (tick, stream): an admitted frame (its tick, stream 0) or the snapshot's load
/// (tick 0, the load's stream, counted); None for any other frame.
pub fn frame() -> Option<(u64, u64)> {
    if gate::active() && gate::boot_phase() == PHASE_ADMITTED {
        return Some((gate::tick(), 0));
    }
    if gate::active() && gate::boot_mode() != 0 && gate::boot_phase() == PHASE_LOADING {
        bump(&STATE.load);
        return Some((0, LOAD_STREAM));
    }
    None
}

/// The ship's portable key and its class; 0 and KEY_NONE without one.
fn ship_key(ship: Address) -> (u64, u32) {
    let mut klass = KEY_NONE;
    let mut key = 0;
    if !ship.is_null()
        && let Some(runtime) = ship.offset(component::RUNTIME_ID.offset).read::<u64>()
        && runtime != 0
    {
        key = c_api::world_identity_key(runtime, &mut klass);
    }
    (key, klass)
}

/// The ship's class (its vtable's 9.00 RVA) when the vtable lies in the image.
fn ship_class(ship: Address) -> Option<u64> {
    if ship.is_null() {
        return None;
    }
    ship.read::<u64>().and_then(c_api::image_rva)
}

/// One draw of `range` for `ship` with `draw` (testable with any draw function).
pub fn run(draw: DrawFn, word: Option<Word<u64>>, range: f32, ship: Address) -> f32 {
    let Some((tick, stream)) = frame() else {
        bump(&STATE.native);
        return c_api::draw_word(draw, word, range);
    };
    let (key, klass) = ship_key(ship);
    if key == 0 {
        if let Some(class) = ship_class(ship) {
            let mut state = lockstep::seed(DOMAIN, tick, 0, class, 1 + stream, u64::from(KEY_NONE));
            bump(&STATE.fallback);
            return draw(&mut state, range);
        }
        bump(&STATE.unmapped);
        return c_api::draw_word(draw, word, range);
    }
    let mut state = lockstep::seed(DOMAIN, tick, key, stream, 0, u64::from(klass));
    bump(&STATE.keyed);
    draw(&mut state, range)
}

/// The trampoline's target: X4's Random::FloatRange, keyed.
pub fn draw(word: Option<Word<u64>>, range: f32, ship: Address) -> f32 {
    run(random::function::FLOAT_RANGE.as_c_fn(), word, range, ship)
}
