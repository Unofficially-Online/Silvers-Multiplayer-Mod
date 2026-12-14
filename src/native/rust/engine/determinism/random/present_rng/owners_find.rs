//! An effect call's owner: the portable key of the object in its eighth argument.
use x4::Address;

use super::c_api::{key_none, world_identity_key};
use super::types::{OWNER_END, OWNER_LOWEST};

/// The portable key of the owner object in the eighth argument (runtime ID 8 bytes in); 0 when it is no
/// user-space pointer, unreadable or without a runtime ID (C's prng_effect_owner).
pub fn owner_find(argument: u64) -> u64 {
    if !(OWNER_LOWEST..OWNER_END).contains(&argument) {
        return 0;
    }
    let runtime = Address::new(argument as usize + 8).read::<u64>().unwrap_or(0);
    if runtime == 0 {
        return 0;
    }
    let mut key_class = key_none();
    world_identity_key(runtime, &mut key_class)
}
