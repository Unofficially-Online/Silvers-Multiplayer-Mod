//! A pointer read from X4's memory (C's uicons_ptr).
use x4::Address;

/// The pointer at `at`, NULL when `at` is NULL or it does not read (the gate's guarded read).
pub fn pointer_at(at: Address) -> Address {
    if at.is_null() {
        return Address::NULL;
    }
    at.read::<Address>().unwrap_or(Address::NULL)
}
