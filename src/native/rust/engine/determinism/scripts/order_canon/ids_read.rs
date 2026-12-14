//! A ware's or a macro's ID text, read in place: an MSVC std::string in an object that lives for the whole process.
use x4::Address;
use x4::data::std_string;

/// Bytes of an ID that is compared at most.
const ID_LIMIT: u64 = 4096;

/// The ID text `at` bytes into `object` (C's oc_id): its first byte and its length. None for a NULL object, an empty
/// or over-long text, a capacity below the size, or a NULL heap text. Plain reads, as C's (size, then capacity).
pub fn read_id(object: Address, at: usize) -> Option<(Address, usize)> {
    if object.is_null() {
        return None;
    }
    let text = object.offset(at);
    let size = text.offset(std_string::SIZE).load_plain::<u64>();
    let capacity = text.offset(std_string::CAPACITY).load_plain::<u64>();
    if size == 0 || size > ID_LIMIT || capacity < size {
        return None;
    }
    let first = if capacity <= u64::from(std_string::proposed::INLINE_CAPACITY) {
        text
    } else {
        text.load_plain::<Address>()
    };
    if first.is_null() { None } else { Some((first, size as usize)) }
}
