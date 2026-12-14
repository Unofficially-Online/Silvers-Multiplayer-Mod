//! The guarded copy for the per-entry hot path (C's md/script_rng/read.h): a fault answers false.
use x4::Address;
use x4::guard;

/// The bytes at `source` into `dest`; false for NULL or a fault (the caller drops the partial copy).
pub fn read_into(source: Address, dest: &mut [u8]) -> bool {
    !source.is_null() && guard::copy(dest, source.as_c())
}

/// Eight bytes at `source` as a word; None for NULL or a fault.
pub fn read_word(source: Address) -> Option<u64> {
    let mut bytes = [0u8; 8];
    read_into(source, &mut bytes).then(|| u64::from_le_bytes(bytes))
}
