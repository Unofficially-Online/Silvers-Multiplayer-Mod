//! The two-slot portable fixture waits on immutable frames and serializes permit acceptance with stop.
pub mod c_api;
mod config_apply;
mod datagrams_send;
mod permit_accept;
mod receipt_wait;
mod tick_wait;
pub(super) mod types;
