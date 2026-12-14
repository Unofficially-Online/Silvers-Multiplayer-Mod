//! Pilot death's numbers the Rust parts use (C's names in pilot_death's parts and pilot_inputs; c_api.rs
//! checks them against C).

/// Slots 1..N (pilot_inputs' PILOT_SLOTS; the Rust name differs, FAQ S30).
pub const PLAYER_SLOTS: u32 = 8;
/// A window's last tick (pilot_inputs' PILOT_TICK_MAX): a longer respawn delay is armed as one past it.
pub const TICK_MAX: u32 = 8_388_607;
/// X4's scan posts forwarded in a slot's scope (PVEHK_SCAN_POSTS): the status row's count.
pub const SCAN_POSTS: u32 = 5;
/// The wares of one suit list (PSUIT_WARES).
pub const SUIT_WARES: usize = 32;
/// The longest ware or macro id of a suit list (PSUIT_ID).
pub const SUIT_ID: usize = 64;
/// The suit wares' text's buffer (`char text[PSUIT_WARES * (PSUIT_ID + 12)]`).
pub const SUIT_TEXT_BYTES: usize = SUIT_WARES * (SUIT_ID + 12);
/// The status method's buffer (`char out[8192]`).
pub const STATUS_BYTES: usize = 8192;
