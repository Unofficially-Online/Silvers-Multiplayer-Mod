//! Peer-to-peer input paths (protocol 5 extension 3, docs/LOCKSTEP-NSLOT-WIRE.txt P2P), the sending side: a second
//! ordinary UDP socket (the relay socket is connected to the relay, so nothing else reaches it), its hello to the
//! relay, the probes to the candidates the relay named (NGP2PPING), the round-trip report (NGP2PRTT) and each sealed
//! proposal sent direct as well (NGDIR: the bytes of the relay's NGFWD). The relay stays the one authority: a direct
//! copy is only an earlier delivery of what the relay forwards. Turn on: native_gate_p2p (gate.adaptive_forward(2)).
use core::ffi::c_int;

use x4::Row;
use x4::net::{INADDR_ANY, INVALID_SOCKET, SocketAddress};

use super::c_api::{
    clients, own_slot, relay_socket, replay_on, report_blob, report_holds, session_token, started, wire_send,
};
use super::state::STATE;
use super::types::{CLIENTS, RING};

/// The candidates the relay names for one slot: the address it saw, then the slot's LAN one.
pub const CANDIDATES: usize = 2;
/// Probes go to every peer this often (milliseconds); each answer is one round-trip sample.
pub const PROBE_MS: u64 = 500;
/// A peer whose answers stopped this long ago is not direct: its copies come by the relay only.
pub const QUIET_MS: u64 = 2000;
/// The hello goes to the relay again this often until the relay answers.
pub const HELLO_MS: u64 = 1000;
/// The round-trip report goes to the relay at most this often.
pub const REPORT_MS: u64 = 500;
/// Bytes of one P2P datagram buffer: a head, two decimals and a blob row (481 bytes) fit.
pub const DIRECT_BYTES: usize = 640;

/// gate.adaptive_forward(on) with on = 2 sets it, 0 or 1 clears it (UI thread; once started only the same value).
pub fn arm(on: bool) -> bool {
    if started() {
        return STATE.p2p.get() == c_int::from(on);
    }
    STATE.p2p.set(c_int::from(on));
    true
}

/// Whether direct paths run: armed, with forwarding, the socket usable, and never in a journal replay.
pub fn armed() -> bool {
    STATE.p2p.get() != 0 && STATE.forward.get() != 0 && STATE.p2p_failed.get() == 0 && !replay_on()
}

/// Empties the tables and counters at the gate start; the arming and the socket stay.
pub fn reset() {
    STATE.p2p_told.set(0);
    STATE.p2p_candidates.fill([SocketAddress::ZERO; CANDIDATES]);
    STATE.p2p_routes.fill(SocketAddress::ZERO);
    STATE.p2p_answered_ms.fill(0);
    STATE.p2p_nonces.fill(0);
    STATE.p2p_probe_qpc.fill(0);
    STATE.p2p_rtt_us.fill(0);
    STATE.p2p_held_us.fill(0);
    STATE.p2p_next_hello_ms.set(0);
    STATE.p2p_next_probe_ms.set(0);
    STATE.p2p_next_report_ms.set(0);
    STATE.p2p_direct_bits.fill(0);
    STATE.p2p_direct_first.set(0);
    STATE.p2p_relay_first.set(0);
    STATE.p2p_mismatched.set(0);
    STATE.p2p_refused.set(0);
    STATE.p2p_sent.set(0);
}

/// The P2P socket, opened and bound to any port on first use; None (and off for good) when that fails.
pub fn socket() -> Option<usize> {
    let held = STATE.p2p_socket.get();
    if held != INVALID_SOCKET {
        return Some(held);
    }
    let opened = x4::net::open_udp();
    if opened == INVALID_SOCKET {
        STATE.p2p_failed.set(1);
        return None;
    }
    if x4::net::bind_to(opened, &SocketAddress::ipv4(INADDR_ANY, 0)) != 0 {
        x4::net::close(opened);
        STATE.p2p_failed.set(1);
        return None;
    }
    STATE.p2p_socket.set(opened);
    Some(opened)
}

/// The hello, probes and report when due (every drain): nothing unless armed.
pub fn poll(now_ms: u64) {
    if !armed() {
        return;
    }
    let Some(sock) = socket() else {
        return;
    };
    if STATE.p2p_told.get() == 0 && now_ms >= STATE.p2p_next_hello_ms.get() {
        STATE.p2p_next_hello_ms.set(now_ms.wrapping_add(HELLO_MS));
        send_hello(sock);
    }
    if STATE.p2p_told.get() != 0 && now_ms >= STATE.p2p_next_probe_ms.get() {
        STATE.p2p_next_probe_ms.set(now_ms.wrapping_add(PROBE_MS));
        send_probes(sock);
    }
    if STATE.p2p_told.get() != 0 && now_ms >= STATE.p2p_next_report_ms.get() {
        STATE.p2p_next_report_ms.set(now_ms.wrapping_add(REPORT_MS));
        send_report(now_ms);
    }
}

/// NGP2PHELLO|5|<token>|<slot>|<LAN ip>|<LAN port> from the P2P socket to the relay's address: the relay sees the
/// socket's mapping; the LAN candidate is this PC's address toward the relay with the P2P socket's port.
fn send_hello(sock: usize) {
    let mut relay = SocketAddress::ZERO;
    let mut length = 16;
    if x4::net::peer_address(relay_socket(), &mut relay, &mut length) != 0 {
        return;
    }
    let mut lan = SocketAddress::ZERO;
    let mut own = SocketAddress::ZERO;
    let (mut a, mut b) = (16, 16);
    let lan_ip = if x4::net::local_address(relay_socket(), &mut lan, &mut a) == 0 { lan.ip() } else { 0 };
    let port = if x4::net::local_address(sock, &mut own, &mut b) == 0 { own.port_number() } else { 0 };
    let mut out = [0u8; DIRECT_BYTES];
    let n = {
        let mut row = Row::begin(&mut out);
        row.append_text("NGP2PHELLO|5|").append_ctext(session_token()).append_text("|");
        row.append_uint(own_slot()).append_text("|").append_uint(lan_ip).append_text("|");
        row.append_uint(u32::from(port));
        row.length()
    };
    send_row(sock, &out, n, &relay);
}

/// Sends `n` bytes of `out` to `to` when the row fitted (0 < n < the buffer).
pub fn send_row(sock: usize, out: &[u8], n: c_int, to: &SocketAddress) -> bool {
    let fits = usize::try_from(n).is_ok_and(|n| n > 0 && n < out.len());
    fits && x4::net::send_to(sock, out, n, to) == n
}

/// One probe round: NGP2PPING|5|<token>|<to>|<slot>|<nonce> to the route of each peer, or to each of its candidates
/// while none answered.
fn send_probes(sock: usize) {
    let mut i = 0;
    while i < clients() as usize && i < CLIENTS {
        if i + 1 != own_slot() as usize && STATE.p2p_candidates.at2(i, 0) != SocketAddress::ZERO {
            STATE.p2p_nonce.set(STATE.p2p_nonce.get().wrapping_add(1).max(1));
            let nonce = STATE.p2p_nonce.get();
            STATE.p2p_nonces.set_at(i, nonce);
            STATE.p2p_probe_qpc.set_at(i, x4::os::performance_counter());
            let route = STATE.p2p_routes.at(i);
            if route != SocketAddress::ZERO {
                send_probe(sock, i, nonce, &route);
            } else {
                for c in 0..CANDIDATES {
                    let to = STATE.p2p_candidates.at2(i, c);
                    if to != SocketAddress::ZERO {
                        send_probe(sock, i, nonce, &to);
                    }
                }
            }
        }
        i += 1;
    }
}

/// One NGP2PPING to slot i+1 at `to`.
fn send_probe(sock: usize, i: usize, nonce: u64, to: &SocketAddress) {
    let mut out = [0u8; 128];
    let n = {
        let mut row = Row::begin(&mut out);
        row.append_text("NGP2PPING|5|").append_ctext(session_token()).append_text("|");
        row.append_u64(i as u64 + 1)
            .append_text("|")
            .append_uint(own_slot())
            .append_text("|")
            .append_u64(nonce);
        row.length()
    };
    send_row(sock, &out, n, to);
}

/// Whether slot i+1 is direct now: it answered a probe within QUIET_MS.
pub fn direct(i: usize, now_ms: u64) -> bool {
    let answered = STATE.p2p_answered_ms.at(i);
    answered != 0
        && now_ms.wrapping_sub(answered) <= QUIET_MS
        && STATE.p2p_routes.at(i) != SocketAddress::ZERO
}

/// The peers direct now and the peers with candidates.
pub fn counts(now_ms: u64) -> (u32, u32) {
    let (mut direct_now, mut named) = (0, 0);
    for i in 0..(clients() as usize).min(CLIENTS) {
        if STATE.p2p_candidates.at2(i, 0) != SocketAddress::ZERO {
            named += 1;
            direct_now += u32::from(direct(i, now_ms));
        }
    }
    (direct_now, named)
}

/// After the report of `tick` went to the relay: the same proposal as NGDIR|5|<token>|<to>|<slot>|<tick>|<blob> to
/// every direct peer (the bytes the relay forwards in NGFWD after its head).
pub fn send_copies(tick: u64, now_ms: u64) {
    if !armed() || STATE.p2p_told.get() == 0 {
        return;
    }
    let Some(sock) = socket() else {
        return;
    };
    let report = (tick % RING as u64) as usize;
    if !report_holds(report, tick) {
        return;
    }
    let blob = report_blob(report);
    for i in 0..(clients() as usize).min(CLIENTS) {
        if i + 1 == own_slot() as usize || !direct(i, now_ms) {
            continue;
        }
        let mut out = [0u8; DIRECT_BYTES];
        let n = {
            let mut row = Row::begin(&mut out);
            row.append_text("NGDIR|5|").append_ctext(session_token()).append_text("|");
            row.append_u64(i as u64 + 1).append_text("|").append_uint(own_slot()).append_text("|");
            row.append_u64(tick).append_text("|").append_chars(blob);
            row.length()
        };
        if send_row(sock, &out, n, &STATE.p2p_routes.at(i)) {
            STATE.p2p_sent.bump();
        }
    }
}

/// NGP2PRTT|5|<token>|<slot>|<direct first>|<relay first>|<mismatched>|<refused>|<sent>|<n>|<peer>,<rtt us>,
/// <held us>,<direct>|... on the relay socket: each named peer's newest round trip (0: none new) and its state.
fn send_report(now_ms: u64) {
    let mut out = [0u8; DIRECT_BYTES];
    let (_, named) = counts(now_ms);
    let n = {
        let mut row = Row::begin(&mut out);
        row.append_text("NGP2PRTT|5|").append_ctext(session_token()).append_text("|").append_uint(own_slot());
        for value in [
            STATE.p2p_direct_first.get(),
            STATE.p2p_relay_first.get(),
            STATE.p2p_mismatched.get(),
            STATE.p2p_refused.get(),
            STATE.p2p_sent.get(),
        ] {
            row.append_text("|").append_u64(value);
        }
        row.append_text("|").append_uint(named);
        for i in 0..(clients() as usize).min(CLIENTS) {
            if STATE.p2p_candidates.at2(i, 0) == SocketAddress::ZERO {
                continue;
            }
            row.append_text("|").append_u64(i as u64 + 1).append_text(",").append_u64(STATE.p2p_rtt_us.at(i));
            row.append_text(",").append_u64(STATE.p2p_held_us.at(i));
            row.append_text(",").append_uint(u32::from(direct(i, now_ms)));
            STATE.p2p_rtt_us.set_at(i, 0);
        }
        row.length()
    };
    let n = usize::try_from(n).unwrap_or(0);
    if n > 0 && n < out.len() {
        wire_send(&out[..n]);
    }
}

/// The status fields when armed: " p2p=<direct>/<named> p2p_first=<direct>/<relay> p2p_mismatched= p2p_refused=
/// p2p_sent=" (nothing when off, so the row stays C's byte for byte).
pub fn write_status(row: &mut Row<'_>) {
    if STATE.p2p.get() == 0 {
        return;
    }
    let (direct_now, named) = counts(x4::net::tick_count_ms());
    row.append_text(" p2p=").append_uint(direct_now).append_text("/").append_uint(named);
    if STATE.p2p_failed.get() != 0 || !armed() {
        row.append_text(" p2p_off=1");
    }
    row.append_text(" p2p_first=").append_u64(STATE.p2p_direct_first.get());
    row.append_text("/").append_u64(STATE.p2p_relay_first.get());
    row.append_text(" p2p_mismatched=").append_u64(STATE.p2p_mismatched.get());
    row.append_text(" p2p_refused=").append_u64(STATE.p2p_refused.get());
    row.append_text(" p2p_sent=").append_u64(STATE.p2p_sent.get());
}
