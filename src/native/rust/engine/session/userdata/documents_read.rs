//! X4's two userdata documents: the profile's document, its children, a child's name and value (all reads
//! guarded, as C's read_local).
use x4::data::{game_client, small_vector, std_string, xml_document, xml_element};
use x4::{Address, image};

use super::types::{CHILDREN_MAX, ChildRead};

/// The profile's document at field `which` (game_client USERDATA or USERDATA_SIGNED); NULL without a profile
/// (udv_document).
pub fn document(which: usize) -> Address {
    match image::read_global::<usize>(&game_client::global::INSTANCE) {
        Some(profile) if profile != 0 => Address::new(profile).offset(which),
        _ => Address::NULL,
    }
}

/// A document's children: the item array and the count; (NULL, 0) without a root or with a broken vector
/// (udv_children).
pub fn children(doc: Address) -> (Address, usize) {
    if doc.is_null() {
        return (Address::NULL, 0);
    }
    let root = match doc.offset(xml_document::proposed::ROOT).read::<usize>() {
        Some(root) if root != 0 => Address::new(root),
        _ => return (Address::NULL, 0),
    };
    let vector = root.offset(xml_element::proposed::CHILDREN);
    let Some(capacity) = vector.offset(small_vector::CAPACITY).read::<u64>() else {
        return (Address::NULL, 0);
    };
    let Some(count) = vector.offset(small_vector::COUNT).read::<u64>() else {
        return (Address::NULL, 0);
    };
    if count > CHILDREN_MAX {
        return (Address::NULL, 0);
    }
    let items = if capacity == u64::from(small_vector::proposed::INLINE_CAPACITY) {
        vector
    } else {
        match vector.read::<usize>() {
            Some(data) if data != 0 => Address::new(data),
            _ => return (Address::NULL, 0),
        }
    };
    (items, count as usize)
}

/// Item `i` of a children array (a child element), None when unreadable (C's read_local(items + i)).
pub fn item(items: Address, i: usize) -> Option<Address> {
    items.offset(i * 8).read::<usize>().map(Address::new)
}

/// A child's name and its value into `value` (0-ended; an MSVC string, inline below 16 bytes of capacity); the
/// value stays '' without a text (udv_child).
pub fn child(child: Address, value: &mut [u8]) -> ChildRead {
    value[0] = 0;
    let unreadable = ChildRead { name: None, ok: false };
    if child.is_null() {
        return unreadable;
    }
    let name = match child.offset(xml_element::proposed::NAME).read::<usize>() {
        Some(name) if name != 0 => Address::new(name),
        _ => return unreadable,
    };
    let text = match child.offset(xml_element::proposed::TEXT).read::<usize>() {
        Some(text) if text != 0 => Address::new(text),
        _ => return ChildRead { name: Some(name), ok: true }, // no text: ''
    };
    let failed = ChildRead { name: Some(name), ok: false };
    let Some(size) = text.offset(std_string::SIZE).read::<u64>() else {
        return failed;
    };
    let Some(capacity) = text.offset(std_string::CAPACITY).read::<u64>() else {
        return failed;
    };
    if size >= value.len() as u64 {
        return failed;
    }
    let data = if capacity >= u64::from(std_string::proposed::INLINE_CAPACITY_10) {
        match text.read::<usize>() {
            Some(data) if data != 0 => Address::new(data),
            _ => return failed,
        }
    } else {
        text
    };
    let size = size as usize;
    if size != 0 && !data.read_into(&mut value[..size]) {
        return failed;
    }
    value[size] = 0;
    ChildRead { name: Some(name), ok: true }
}

/// The bytes of X4's 0-ended text at `text`, read as C's loops read them (plain loads), at most `max`.
pub fn text_bytes(text: Address, max: usize, out: &mut [u8]) -> usize {
    let mut n = 0;
    while n < max && n < out.len() {
        let byte = text.offset(n).load_plain::<u8>();
        if byte == 0 {
            break;
        }
        out[n] = byte;
        n += 1;
    }
    n
}
