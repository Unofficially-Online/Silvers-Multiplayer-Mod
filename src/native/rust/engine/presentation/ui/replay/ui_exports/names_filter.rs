//! Which exports are redirected, by name: names that read as queries are left alone, and so is the userdata
//! view's own entry. Names are NUL-terminated text in the image, read byte by byte as strncmp / strcmp do.
use x4::Address;

use super::types::{QUERY_PREFIXES, USER_DATA_EXPORT};

/// The byte `i` of the text at `name`.
fn read_byte(name: Address, i: usize) -> u8 {
    name.offset(i).load_plain::<u8>()
}

/// True when the text at `name` starts with `prefix` (C's `!strncmp(name, prefix, strlen(prefix))`: the first
/// differing byte, a NUL included, ends the compare).
fn starts_with(name: Address, prefix: &[u8]) -> bool {
    prefix.iter().enumerate().all(|(i, &c)| read_byte(name, i) == c)
}

/// 1 when the name reads as a query: a query prefix not followed by a lowercase letter (ux_is_query; "Is" in IsX,
/// not in "Issue").
pub fn is_query(name: Address) -> bool {
    QUERY_PREFIXES
        .iter()
        .any(|prefix| starts_with(name, prefix) && !read_byte(name, prefix.len()).is_ascii_lowercase())
}

/// True when the name is exactly "SetUserData" (C's `!strcmp(name, "SetUserData")`).
pub fn is_user_data(name: Address) -> bool {
    starts_with(name, USER_DATA_EXPORT) && read_byte(name, USER_DATA_EXPORT.len()) == 0
}
