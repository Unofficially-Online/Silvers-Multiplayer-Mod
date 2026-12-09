//! A peer's candidate addresses and decisions: which addresses may be probed, the candidate list (LAN, MAPPED,
//! PUBLIC, then at most two peer-reflexive), the valid-address ring, RELAY, the unpunchable pairs and the own
//! classification. Both clients of a pair must decide alike, so every rule is C's.
use x4::CText;

use super::types::{
    Addr, CAND_LAN, CAND_MAPPED, CAND_PRFLX, CANDIDATES_MAX, Candidate, Core, FILTER_OPEN, FILTER_PORT,
    FILTER_UNKNOWN, MAP_EDM, MAP_EIM, MAP_OPEN, MAP_UNKNOWN, PEER_RELAY, Peer, VALID,
};

/// 10/8, 172.16/12, 192.168/16, 100.64/10 (CGN), 169.254/16 (C's nat_ip_private).
pub fn ip_private(ip: u32) -> bool {
    (ip >> 24) == 10
        || (ip >> 20) == (172 << 4 | 1)
        || (ip >> 16) == (192 << 8 | 168)
        || (ip >> 22) == (100 << 2 | 1)
        || (ip >> 16) == (169 << 8 | 254)
}

/// 127/8 (C's nat_ip_loopback).
pub fn ip_loopback(ip: u32) -> bool {
    (ip >> 24) == 127
}

/// Never a probe target: unspecified, this-network, multicast, reserved and broadcast (C's nat_ip_unusable).
pub fn ip_unusable(ip: u32) -> bool {
    ip == 0 || (ip >> 24) == 0 || (ip >> 28) >= 14
}

/// Whether slot k is one this core finds a path to (C's nat_wanted).
pub fn wanted(n: &Core, k: u32) -> bool {
    k >= 1 && k <= n.cfg.clients && (n.cfg.want.wrapping_shr(k) & 1) != 0
}

/// Whether `a` may be a candidate of `kind` (C's nat_candidate_ok): loopback only for tests, LAN must be private,
/// MAPPED must not be (tests excepted).
pub fn candidate_ok(n: &Core, a: Addr, kind: u32) -> bool {
    if a.ip == 0 || a.port == 0 || ip_unusable(a.ip) {
        return false;
    }
    if ip_loopback(a.ip) {
        return n.cfg.allow_loopback != 0;
    }
    if kind == CAND_LAN {
        return ip_private(a.ip);
    }
    if kind == CAND_MAPPED {
        return !ip_private(a.ip) || n.cfg.allow_loopback != 0;
    }
    true
}

/// Adds `a` to slot k's candidates (C's nat_candidate_add): an existing address only raises its kind (no check);
/// a new one needs the check, room, and for PRFLX fewer than two. Its index, or -1.
pub fn candidate_add(n: &mut Core, k: usize, a: Addr, kind: u32) -> i32 {
    let ncand = n.peer[k].ncand as usize;
    for i in 0..ncand {
        let c = &mut n.peer[k].cand[i];
        if c.addr == a {
            if kind > c.kind {
                c.kind = kind;
            }
            return i as i32;
        }
    }
    if !candidate_ok(n, a, kind) || n.peer[k].ncand >= CANDIDATES_MAX {
        return -1;
    }
    let p = &mut n.peer[k];
    if kind == CAND_PRFLX && p.cand[..ncand].iter().filter(|c| c.kind == CAND_PRFLX).count() >= 2 {
        return -1;
    }
    p.cand[ncand] = Candidate { addr: a, kind, confirmed: 0 };
    p.ncand += 1;
    ncand as i32
}

/// Remembers `a` delivered an authenticated message (C's nat_valid_add: four distinct, then the oldest replaced).
pub fn valid_add(p: &mut Peer, a: Addr) {
    if p.valid[..p.nvalid as usize].contains(&a) {
        return;
    }
    if p.nvalid < VALID {
        p.valid[p.nvalid as usize] = a;
        p.nvalid += 1;
    } else {
        p.valid[p.nvalid_next as usize] = a;
        p.nvalid_next = (p.nvalid_next + 1) % VALID;
    }
}

/// The peer goes to RELAY for `reason`; final means never asked again (C's nat_relay).
pub fn relay(p: &mut Peer, now: u64, reason: CText, last: bool, retry_ms: u32) {
    p.state = PEER_RELAY;
    p.decided = 1;
    p.reason = reason;
    p.selected = -1;
    p.retry_at = if last { u64::MAX } else { now.wrapping_add(u64::from(retry_ms)) };
}

/// Pairs hole punching cannot connect without port prediction: both mappings endpoint-dependent, or one
/// endpoint-dependent against port-dependent filtering (C's nat_pair_unpunchable).
pub fn pair_unpunchable(my_map: u32, my_filter: u32, peer_map: u32, peer_filter: u32) -> bool {
    if my_map == MAP_EDM && peer_map == MAP_EDM {
        return true;
    }
    if my_map == MAP_EDM && peer_filter == FILTER_PORT {
        return true;
    }
    peer_map == MAP_EDM && my_filter == FILTER_PORT
}

/// Decides the own mapping and filtering from what the relay saw (C's nat_classify).
pub fn classify(n: &mut Core, now: u64) {
    n.classified = 1;
    n.next_hello = now;
    n.mapping = if n.seen_ok[0] != 0 && n.cfg.lan.ip != 0 && n.seen[0] == n.cfg.lan {
        MAP_OPEN
    } else if n.seen_ok[0] != 0 && n.seen_ok[1] != 0 {
        if n.seen[0] == n.seen[1] { MAP_EIM } else { MAP_EDM }
    } else {
        MAP_UNKNOWN
    };
    n.filter = if n.ftest_ok != 0 {
        FILTER_OPEN
    } else if n.seen_ok[0] != 0 {
        FILTER_PORT
    } else {
        FILTER_UNKNOWN
    };
}
