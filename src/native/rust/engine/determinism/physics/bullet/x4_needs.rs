//! The original entries have generated RVAs but this module checks only their first 32 bytes.
use x4::data::{bullet, zone};
use x4::mem;

/// Check creation before Move with the two original prefix digests.
pub fn pins_ok() -> bool {
    mem::hash_ok_at(
        zone::proposed::function::CREATE_BULLET.address(),
        32,
        c"888c3c759fbd81b7da71c3005dc04088abc8dca28695bb53950761e6dc4b641d",
    ) && mem::hash_ok_at(
        bullet::function::MOVE.address(),
        32,
        c"5c2c66d25003bf15ecb36c641c6e46659067754dd45460a4b3575c1382e587bc",
    )
}
