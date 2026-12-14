//! Routes to the peers: the NAT module decides each pending peer's direct route, unreachable, or not yet.
use x4::net::SocketAddress;

use super::c_api::{clients, nat_route};
use super::socket_arm::socket;
use super::state::STATE;

/// Asks the NAT module about every pending peer, in slot order (C's peer_poll_routes): a decided route is kept
/// and its bit routed, an unreachable peer counted; a peer still punching stays pending.
pub fn resolve_routes() {
    for i in 0..clients() {
        if STATE.pending.get() & (1u32 << i) == 0 {
            continue;
        }
        let mut route = SocketAddress::ZERO;
        let decided = nat_route(socket(), i + 1, &mut route);
        if decided < 0 {
            continue;
        }
        STATE.pending.set(STATE.pending.get() & !(1u32 << i));
        if decided != 0 {
            let mut routes = STATE.routes.get();
            routes[i as usize] = route;
            STATE.routes.set(routes);
            STATE.routed.set(STATE.routed.get() | 1u32 << i);
        } else {
            STATE.unreachable.bump();
        }
    }
}
