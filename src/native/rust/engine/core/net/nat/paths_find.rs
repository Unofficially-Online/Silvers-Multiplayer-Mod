//! The answers the peer link layer asks for: a slot's route (DIRECT with its address and round trip, RELAY, or
//! PENDING: use the relay meanwhile), and which slot an address belongs to.
use core::ffi::c_int;

use super::candidates_resolve::wanted;
use super::types::{Addr, Core, PATH_DIRECT, PATH_PENDING, PATH_RELAY, PEER_DIRECT};

/// Slot k's route (C's nat_core_path): DIRECT with (path, rtt), else RELAY or PENDING and None.
pub fn find_path(n: &Core, k: u32) -> (c_int, Option<(Addr, u32)>) {
    if n.closed != 0 || !wanted(n, k) {
        return (PATH_RELAY, None);
    }
    let p = &n.peer[k as usize];
    if p.state == PEER_DIRECT {
        return (PATH_DIRECT, Some((p.path, p.rtt_ms)));
    }
    (if p.decided != 0 { PATH_RELAY } else { PATH_PENDING }, None)
}

/// The wanted direct slot whose path or valid addresses hold `from` (C's nat_core_peer_of): 0 for none.
pub fn find_peer(n: &Core, from: Addr) -> u32 {
    for k in 1..=n.cfg.clients {
        if !wanted(n, k) || n.peer[k as usize].state != PEER_DIRECT {
            continue;
        }
        let p = &n.peer[k as usize];
        if p.path == from || p.valid[..p.nvalid as usize].contains(&from) {
            return k;
        }
    }
    0
}
