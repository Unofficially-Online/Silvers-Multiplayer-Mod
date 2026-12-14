//! The generated SetVelocity function names the entry. This observer pins its first 32 bytes.
use x4::data::navigation_controller::function::SET_VELOCITY;
use x4::mem;

/// The prefix required by velocity_install on both supported builds.
pub fn velocity_matches() -> bool {
    mem::hash_ok_at(
        SET_VELOCITY.address(),
        32,
        c"846e0b6c963b5d1c56fc29abb07f663ed9357b194992419c76cb8f82871b330f",
    )
}
