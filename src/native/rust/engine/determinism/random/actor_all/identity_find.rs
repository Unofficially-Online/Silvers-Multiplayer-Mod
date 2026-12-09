//! An actor's portable ID through the module's own guarded copy.
use x4::Address;
use x4::data::component;
use x4::guard::{self, Filter};

use super::c_api;

/// Copy `dest.len()` bytes from `source` under an access-violation guard; false for NULL or a fault
/// (C's actor_all_read: its own __try around a copy).
pub fn guarded_read(source: Address, dest: &mut [u8]) -> bool {
    if source.is_null() {
        return false;
    }
    guard::catch_scope(Filter::AccessViolation, |scope| scope.copy(dest, source)).is_ok()
}

/// Eight bytes at `source` through the guarded copy.
pub fn guarded_u64(source: Address) -> Option<u64> {
    let mut bytes = [0u8; 8];
    if guarded_read(source, &mut bytes) { Some(u64::from_le_bytes(bytes)) } else { None }
}

/// The portable ID of the object at `object` (its runtime ID looked up by world identity); 0 when it has none.
/// `key_class` is set to world identity's none first.
pub fn identity_find(object: Address, key_class: &mut u32) -> u64 {
    *key_class = c_api::world_key_none();
    if object.is_null() {
        return 0;
    }
    let runtime = match guarded_u64(object.offset(component::RUNTIME_ID.offset)) {
        Some(runtime) if runtime != 0 => runtime,
        _ => return 0,
    };
    c_api::world_identity_key(runtime, key_class)
}
