//! Sync view: the relay's once-a-second verdict (last compared tick, mismatches, first differing tick, digests,
//! round trips, k, pilot), kept for the session page and the in-game box. Display only: nothing of the simulation,
//! the wire or the permits reads it. Turn on: the relay's --sync-status; native_gate_sync_view is the Lua page.
//! History: docs/native/history/sync_view.md
mod c_api;
mod datagrams_decode;
mod state;
mod status_write;
mod types;

pub use datagrams_decode::decode_datagram;
pub use status_write::write_status;
pub use types::TEXT_MAX_BYTES;

use state::STATE;

/// Forgets every verdict (C's sync_view_reset; lookahead_reset at the gate start).
pub fn reset() {
    STATE.text.set_at(0, 0);
    STATE.count.set(0);
    STATE.refused.set(0);
    STATE.at_ms.set(0);
}
