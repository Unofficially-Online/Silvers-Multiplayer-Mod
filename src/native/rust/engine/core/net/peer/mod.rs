//! Peer links (protocol 4, k >= 1): each sealed input also goes straight to every other player over a second UDP
//! socket; a client may run up to m ticks past the relay's permits on all N records, and every permit still
//! checks them (104: a peer copy differs; 108: two peer copies differ; 103: a second final copy). The relay stays
//! the referee and hears of each stop first. Kept C part: the NAT and crypto module tables and the NAT traversal
//! glue (peer/c_stubs.h, peer/c_traversal.h). Turn on: gate.peer_links(m[, P]). History: docs/native/history/peer.md
mod answers_decode;
mod c_api;
mod datagrams_read;
mod entries_find;
mod hellos_write;
mod notices_write;
mod permits_verify;
mod records_decode;
mod records_encode;
mod records_latch;
mod routes_resolve;
mod socket_arm;
mod state;
mod status_write;
mod types;
mod window_set;

use x4::net::SocketAddress;

use crate::core::net::wire_crypto::{Key, Tx};

use c_api::traversal_reset;
use state::STATE;
use types::{Entry, LINKS_HELLO, LINKS_OFF};

/// Empties the links at the gate start (C's peer_reset, from lookahead_reset): the socket closed, nothing held,
/// the counters, the NAT core and the group keys cleared; the configured window, rendezvous and NAT module stay.
pub fn reset() {
    socket_arm::close();
    STATE.entries.fill(Entry::EMPTY);
    STATE.links.set(if window_set::is_on() { LINKS_HELLO } else { LINKS_OFF });
    STATE.routed.set(0);
    STATE.pending.set(0);
    STATE.final_tick.set(0);
    STATE.last_tick.set(0);
    STATE.hello_ms.set(0);
    STATE.hello_sent.set(0);
    STATE.routes.fill(SocketAddress::ZERO);
    STATE.advertised.fill(SocketAddress::ZERO);
    STATE.relay.set(SocketAddress::ZERO);
    for counter in
        [&STATE.sent, &STATE.received, &STATE.dropped, &STATE.duplicates, &STATE.stale, &STATE.runs]
    {
        counter.set(0);
    }
    STATE.first.set(0);
    STATE.relay_first.set(0);
    STATE.lead_us.set(0);
    STATE.behind_max.set(0);
    STATE.unreachable.set(0);
    traversal_reset();
    STATE.wc_tx.set(Tx { k: Key::ZERO, next: 0 }); // C's crypto_wipe: a store to the static, never elided
    STATE.wc_keys.fill(Key::ZERO);
    STATE.wc_ready.set(0);
    STATE.forged.set(0);
}
