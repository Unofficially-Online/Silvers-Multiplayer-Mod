//! The peer socket: opened on the first sealed report (loopback for a loopback relay, else any address, on the
//! NAT module's port), datagrams sent from it, and closed exactly once from any thread.
use core::sync::atomic::Ordering;

use x4::net::{self, AF_INET, INADDR_ANY, INADDR_LOOPBACK, INVALID_SOCKET, Socket, SocketAddress};

use super::c_api::{nat_local_port, relay_socket};
use super::state::STATE;

/// The peer socket as C reads it (a plain read; INVALID_SOCKET while none).
pub fn socket() -> Socket {
    STATE.socket.load(Ordering::Relaxed) as Socket
}

/// Takes the socket exactly once and closes it (C's peer_close, any thread: InterlockedExchange64).
pub fn close() {
    let owned = STATE.socket.swap(INVALID_SOCKET as u64, Ordering::SeqCst) as Socket;
    if owned != INVALID_SOCKET {
        net::close(owned);
    }
}

/// Opens and binds the peer socket (C's peer_open_socket): true when open; false when the relay connection has
/// no IPv4 peer, or the socket or its bind failed (then nothing is kept).
pub fn open_socket() -> bool {
    if socket() != INVALID_SOCKET {
        return true;
    }
    let mut relay = SocketAddress::ZERO;
    let mut size = core::mem::size_of::<SocketAddress>() as i32;
    let connection = relay_socket();
    if connection == INVALID_SOCKET
        || net::peer_address(connection, &mut relay, &mut size) != 0
        || relay.family != AF_INET
    {
        return false;
    }
    let s = net::open_udp();
    if s == INVALID_SOCKET {
        return false;
    }
    let port = nat_local_port();
    let mut local = SocketAddress::ZERO;
    local.family = AF_INET;
    local.port = (if port <= 65535 { port as u16 } else { 0 }).to_be();
    local.address =
        if relay.address == INADDR_LOOPBACK.to_be() { INADDR_LOOPBACK.to_be() } else { INADDR_ANY.to_be() };
    if net::bind_to(s, &local) != 0 {
        net::close(s);
        return false;
    }
    STATE.relay.set(relay);
    STATE.socket.store(s as u64, Ordering::Relaxed);
    true
}

/// Sends `length` bytes of `data` to `to` from the peer socket when it is open; Winsock's answer is not read
/// (C's peer_send).
pub fn send_to_peer(to: &SocketAddress, data: &[u8], length: usize) {
    let s = socket();
    if s != INVALID_SOCKET {
        net::send_to(s, data, length as i32, to);
    }
}
