//! Check ownership of the fixed clocks and sample the physical guards around each frame.
use super::types::{Boundary, Hold};
use super::{c_api as c, x4_needs as game};

/// A single branch check is insufficient if the main loop or fixed delta has been restored.
fn owned() -> bool {
    let expected = (1.0_f64 / 60.0).to_bits();
    c::installed() != 0
        && c::dt_installed() != 0
        && c::dt_restored() == 0
        && c::fixed_bits() == expected
        && game::main_word().read::<u64>().is_some_and(|word| word == c::patched_word())
        && game::fixed_step(expected)
}

/// Check ownership on both sides of the code hashes.
pub fn pins() -> bool {
    owned() && game::clock_code() && owned()
}

/// Clear every field before retaining the caller and reading the first guard.
pub fn read(out: &mut Hold, at: Boundary) -> bool {
    c::clear_hold(out);
    out.frame = at.frame.value();
    !at.frame.is_null()
        && at.loading == 0
        && owned()
        && c::identity_installed() != 0
        && c::identity_restored() == 0
        && game::import_word().read::<u64>().is_some_and(|word| word == c::identity_word())
        && game::clocks(out)
        && c::finite(out.game, 0) != 0
        && c::finite(out.real, 0) != 0
        && c::finite(out.unpaused, 0) != 0
        && c::read_banks(&mut out.banks) != 0
}

/// A complete read is required before a guard can be compared.
pub fn sample(at: Boundary) -> Option<Hold> {
    let mut hold = Hold::default();
    read(&mut hold, at).then_some(hold)
}

/// Perform both fresh reads before comparing even the first one.
pub fn current(held: &Hold, at: Boundary) -> bool {
    let mut first = Hold::default();
    let mut second = Hold::default();
    held.game == c::game().to_bits()
        && held.real == c::real().to_bits()
        && read(&mut first, at)
        && read(&mut second, at)
        && *held == first
        && *held == second
}
