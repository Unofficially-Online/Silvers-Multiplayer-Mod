//! Names in X4's memory: an MSVC std::string, a macro's and a connection's names, the macro database by name, a
//! macro definition's connection by name as X4's plan import finds it.
use x4::Address;
use x4::data::{component_definition, connection, r#macro};

use super::c_api;
use super::pointers_read::pointer_at;
use super::types::{Name, STRING_CAPACITY, STRING_INLINE_CAPACITY, STRING_MAX, STRING_SIZE};

/// What a std::string read wrote into its buffer and what it found.
#[derive(Clone, Copy)]
pub struct StringRead {
    /// Bytes written into the buffer, its NUL included (C's out[0 ..= size]); 0 when nothing was copied.
    pub written: usize,
    /// The length when the text is ASCII without a NUL, None otherwise.
    pub length: Option<usize>,
}

/// The MSVC std::string at `at` into `out` (buffer or pointer, size +0x10, capacity +0x18): ASCII, at most
/// STRING_MAX bytes (C's uicons_std_string).
pub fn std_string(at: Address, out: &mut Name) -> StringRead {
    let failed = StringRead { written: 0, length: None };
    if at.is_null() {
        return failed;
    }
    let Some(size) = at.offset(STRING_SIZE).read::<u64>() else { return failed };
    let Some(capacity) = at.offset(STRING_CAPACITY).read::<u64>() else { return failed };
    if size > STRING_MAX as u64 {
        return failed;
    }
    let mut data = at;
    if capacity >= STRING_INLINE_CAPACITY {
        match at.read::<Address>() {
            Some(pointer) => data = pointer,
            None => return failed,
        }
    }
    let size = usize::try_from(size).unwrap_or(STRING_MAX);
    if size != 0 && (data.is_null() || !data.read_into(&mut out[..size])) {
        return failed;
    }
    out[size] = 0;
    let ascii = out[..size].iter().all(|&byte| byte != 0 && byte < 0x80);
    StringRead { written: size + 1, length: if ascii { Some(size) } else { None } }
}

/// A macro's name into `out`: its length, None when it does not read (C's uicons_macro_name).
pub fn macro_name(macro_at: Address, out: &mut Name) -> Option<usize> {
    if macro_at.is_null() {
        return None;
    }
    std_string(macro_at.offset(r#macro::NAME), out).length
}

/// A connection's name into `out`: its length, None when it does not read (C's uicons_connection_name).
pub fn connection_name(connection_at: Address, out: &mut Name) -> Option<usize> {
    if connection_at.is_null() {
        return None;
    }
    std_string(connection_at.offset(connection::NAME), out).length
}

/// X4's macro of this name, NULL none (C's uicons_macro: the database pointer is read first, then asked).
pub fn find_macro(name: &[u8]) -> Address {
    let database = pointer_at(c_api::macro_database_at());
    match c_api::functions().find_macro {
        Some(find) if !database.is_null() && !name.is_empty() => c_api::call_find_macro(find, database, name),
        _ => Address::NULL,
    }
}

/// The lower-case name's hash X4's connection table is sorted by (basis, multiply, then xor; C's uicons_name_hash).
pub fn name_hash(name: &[u8]) -> u64 {
    let mut hash = u64::from(connection::proposed::NAME_HASH_BASIS);
    for &byte in name {
        hash = hash.wrapping_mul(u64::from(connection::proposed::NAME_HASH_PRIME));
        hash ^= u64::from(byte.to_ascii_lowercase());
    }
    hash
}

/// The macro definition's connection of this name, NULL none: a lower bound by hash over the sorted table, then an
/// equal hash (C's uicons_connection).
pub fn find_connection(macro_at: Address, name: &[u8]) -> Address {
    let definition =
        if macro_at.is_null() { Address::NULL } else { pointer_at(macro_at.offset(r#macro::DEFINITION)) };
    if definition.is_null() || name.is_empty() {
        return Address::NULL;
    }
    let hash = name_hash(name);
    if hash == u64::from(connection::proposed::NAME_HASH_BASIS) {
        return Address::NULL;
    }
    let table = definition.offset(component_definition::proposed::CONNECTIONS);
    let begin = pointer_at(table);
    let end = pointer_at(table.offset(8));
    let record_bytes = connection::proposed::SIZE as usize;
    if begin.is_null() || end < begin || !(end.value() - begin.value()).is_multiple_of(record_bytes) {
        return Address::NULL;
    }
    let count = (end.value() - begin.value()) / record_bytes;
    let hash_at = |index: usize| begin.offset(index * record_bytes + connection::ID).read::<u64>();
    let (mut low, mut high) = (0, count);
    while low < high {
        let middle = low + (high - low) / 2;
        let Some(at) = hash_at(middle) else { return Address::NULL };
        if at >= hash {
            high = middle;
        } else {
            low = middle + 1;
        }
    }
    if low >= count || hash_at(low) != Some(hash) {
        return Address::NULL;
    }
    begin.offset(low * record_bytes)
}
