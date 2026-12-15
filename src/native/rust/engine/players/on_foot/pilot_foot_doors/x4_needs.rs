//! Fields traversed under the door refresh fault guard.
use x4::Address;

/// Each node holds the room key and the vector of entries for that room.
pub fn room_entries(node: Address) -> (Address, Address) {
    (node.offset(16).load_plain(), node.offset(32).load_plain())
}

/// One past the final entry in a room's vector.
pub fn entries_end(vector: Address) -> Address {
    vector.offset(8).load_plain()
}

/// First connection record for this component.
pub fn first_record(entry: Address) -> Address {
    entry.offset(8).load_plain()
}

/// One past the last connection record for this component.
pub fn records_end(entry: Address) -> Address {
    entry.offset(16).load_plain()
}

/// Next component in the room's vector.
pub fn next_entry(entry: Address) -> Address {
    entry.offset(32)
}

/// Next connection record in the component's vector.
pub fn next_record(record: Address) -> Address {
    record.offset(104)
}

/// Only the lock byte of a matching connection may be changed.
pub fn lock_byte(record: Address) -> Address {
    record.offset(28)
}
