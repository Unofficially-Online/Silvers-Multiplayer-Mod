//! Read-only checks on the gate's shared thunk page before a slot is used.
mod c_api;
mod page_check;

pub(super) use page_check::{MAX_SLOT_BYTES, PAGE_BYTES};
