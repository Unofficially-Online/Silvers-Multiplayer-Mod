//! The id the macro constructor will give (0xa25904, 0xa266cc .. 0xa2673b): the database's hash, FNV-1 with a
//! 64-bit state over the lowercased id with each byte sign-extended, of the node's name attribute, or of the
//! template's id when the node has no name.
use x4::Address;
use x4::data::{r#macro, macro_database, msvc_string, xml_node};

use super::c_api;
use super::types::{ID_LENGTH_LIMIT, INLINE_CAPACITY};

/// The database's hash of `length` bytes at `text`, each lowercased first (C's ma_hash_lower).
pub fn hash_lower(text: Address, length: usize) -> u64 {
    let mut hash = u64::from(macro_database::proposed::ID_HASH_BASIS);
    for i in 0..length {
        let mut c = text.offset(i).load_plain::<i8>();
        if (b'A' as i8..=b'Z' as i8).contains(&c) {
            c += (b'a' - b'A') as i8;
        }
        hash = hash.wrapping_mul(u64::from(macro_database::proposed::ID_HASH_PRIME));
        hash ^= c as i64 as u64;
    }
    hash
}

/// The hash of the id an MSVC std::string holds; NULL, empty or longer than the limit hash as "" (C's
/// ma_hash_string).
pub fn hash_string(string: Address) -> u64 {
    if string.is_null() {
        return hash_lower(Address::NULL, 0);
    }
    let size = string.offset(msvc_string::proposed::LENGTH as usize).load_plain::<u64>();
    let capacity = string.offset(msvc_string::proposed::CAPACITY as usize).load_plain::<u64>();
    if size == 0 || size > ID_LENGTH_LIMIT {
        return hash_lower(Address::NULL, 0);
    }
    let text = if capacity < INLINE_CAPACITY { string } else { string.load_plain::<Address>() };
    if text.is_null() { hash_lower(Address::NULL, 0) } else { hash_lower(text, size as usize) }
}

/// The id the constructor will give a macro read from `node` over `template` (C's ma_predict).
pub fn predict(node: Address, template: Address) -> u64 {
    let fallback = if template.is_null() { Address::NULL } else { template.offset(r#macro::NAME) };
    if node.is_null() || node.offset(xml_node::proposed::TAG).load_plain::<i32>() == 0 {
        return hash_string(fallback);
    }
    hash_string(c_api::attribute(node, xml_node::proposed::ATTRIBUTE_NAME, fallback))
}
