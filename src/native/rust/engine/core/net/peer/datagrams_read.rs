//! Reading the peer socket: every queued datagram, bounded per call and never blocking; once per wait round the
//! drain, the hello, the NAT core's timers and pending routes; and the wait on both sockets.
use x4::net::{self, AF_INET, INVALID_SOCKET, SocketAddress, TimeValue, WSAETIMEDOUT, WSAEWOULDBLOCK};

use super::c_api::{relay_socket, scratch_bytes, traversal_service};
use super::hellos_write::write_hello;
use super::records_decode::decode_datagram;
use super::routes_resolve::resolve_routes;
use super::socket_arm::socket;
use super::state::STATE;
use super::types::{DATAGRAM_MAX, DRAIN_ROUNDS, LINKS_ACTIVE};
use super::window_set::is_on;

/// Takes the datagrams queued on the peer socket, at most DRAIN_ROUNDS (C's peer_drain): 0, or the first stop
/// reason (later datagrams stay queued). A receive error (a departed peer's ICMP) never stops.
pub fn drain() -> u32 {
    for _ in 0..DRAIN_ROUNDS {
        if socket() == INVALID_SOCKET {
            break;
        }
        let mut queued = 0u32;
        if net::bytes_queued(socket(), &mut queued) != 0 || queued == 0 {
            return 0;
        }
        let mut from = SocketAddress::ZERO;
        let mut size = core::mem::size_of::<SocketAddress>() as i32;
        let scratch = scratch_bytes();
        let count = net::recv_from(socket(), scratch, DATAGRAM_MAX as i32, &mut from, &mut size);
        if count < 0 {
            continue;
        }
        if count as u32 >= DATAGRAM_MAX || from.family != AF_INET {
            STATE.dropped.bump();
            continue;
        }
        let reason = decode_datagram(&scratch[..count as usize], &from);
        if reason != 0 {
            return reason;
        }
    }
    0
}

/// Once per wait round and frame (C's peer_poll): the queued datagrams (a stop is returned at once), the hello,
/// the NAT core's timers, pending routes. 0 or the stop reason.
pub fn poll(now: u64) -> u32 {
    if !is_on() {
        return 0;
    }
    let reason = drain();
    if reason != 0 {
        return reason;
    }
    write_hello(now);
    traversal_service(now);
    if STATE.pending.get() != 0 && STATE.links.get() == LINKS_ACTIVE {
        resolve_routes();
    }
    0
}

/// Waits up to `ms` for either socket, then drains the peer socket (C's peer_block): 1 readable (`reason` the
/// drain's), 0 time-out, -1 a socket error.
pub fn block(ms: u32, reason: &mut u32) -> i32 {
    let connection = relay_socket();
    let peer = socket();
    let wait = TimeValue { seconds: (ms / 1000) as i32, microseconds: (ms % 1000) as i32 * 1000 };
    let top = if connection > peer { connection } else { peer };
    let ready = net::wait_readable(top.wrapping_add(1) as i32, &[connection, peer], &wait);
    *reason = 0;
    if ready < 0 {
        let error = net::last_error();
        return if error == WSAEWOULDBLOCK || error == WSAETIMEDOUT { 0 } else { -1 };
    }
    if ready != 0 {
        *reason = drain();
    }
    i32::from(ready > 0)
}
