//! This client's own records out: each sealed proposal, held for its apply tick and sent once to every routed
//! peer, as a wire crypto record (gate.wire_crypto armed) or as an NGPREC text through the crypto module.
use x4::Row;
use x4::net::{INVALID_SOCKET, tick_count_ms};

use crate::core::net::wire_crypto::{BLOB_MAX, compute_peer_key, encode_peer_datagram, unhex};

use super::c_api::{
    clients, crypto_armed, crypto_group, crypto_keyed, crypto_seal, crypto_sid, crypto_sign,
    crypto_sign_secret, own_slot, scratch_bytes, session_token, window_k,
};
use super::datagrams_read::poll;
use super::entries_find::{find_entry, mark_complete};
use super::routes_resolve::resolve_routes;
use super::socket_arm::{open_socket, send_to_peer, socket};
use super::state::STATE;
use super::types::{DATAGRAM_BYTES, LINKS_ACTIVE, LINKS_FAILED, LINKS_HELLO, SIGNATURE_HEX_MAX, VERSION};
use super::window_set::is_on;

/// Derives the group keys once the roster is held (C's peer_wc_keys_ready): this slot's sending stream and every
/// slot's key. True when ready.
pub fn keys_ready() -> bool {
    if STATE.wc_ready.get() != 0 {
        return true;
    }
    let slot = own_slot();
    if !crypto_keyed() || slot < 1 || slot > clients() {
        return false;
    }
    let group = crypto_group();
    let sid = crypto_sid();
    let mut tx = STATE.wc_tx.get();
    tx.next = 0;
    tx.k = compute_peer_key(&group, &sid, 0, slot);
    STATE.wc_tx.set(tx);
    let mut keys = STATE.wc_keys.get();
    for s in 1..=clients() {
        keys[(s - 1) as usize] = compute_peer_key(&group, &sid, 0, s);
    }
    STATE.wc_keys.set(keys);
    STATE.wc_ready.set(1);
    true
}

/// This slot's wire crypto record of `tick`, signed and sealed into the scratch buffer: its length, 0 = do not
/// send (C's peer_wc_seal).
fn seal_wire_record(tick: u64, blob: &[u8]) -> usize {
    let hex = blob.len();
    let mut bytes = [0u8; BLOB_MAX];
    if !keys_ready() || !hex.is_multiple_of(2) || hex / 2 > BLOB_MAX || !unhex(&mut bytes, blob, hex / 2) {
        return 0;
    }
    let mut tx = STATE.wc_tx.get();
    let mut secret = crypto_sign_secret();
    let size = encode_peer_datagram(
        Some(&mut tx),
        Some(&crypto_sid()),
        Some(&secret),
        clients(),
        window_k(),
        tick,
        Some(&bytes[..hex / 2]),
        hex / 2,
        Some(scratch_bytes()),
    );
    STATE.wc_tx.set(tx);
    x4::crypto::wipe(&mut secret);
    size
}

/// The stub path's record: the NGPREC text, its signature appended after a '|', sealed by the crypto module into
/// the scratch buffer: its length, 0 = do not send (C's peer_text_seal).
fn seal_text_record(tick: u64, blob: &[u8]) -> usize {
    let mut text = [0u8; DATAGRAM_BYTES];
    let mut signature = [0u8; SIGNATURE_HEX_MAX as usize + 1];
    let n = {
        let mut row = Row::begin(&mut text);
        row.append_text("NGPREC|").append_uint(VERSION).append_text("|").append_ctext(session_token());
        row.append_text("|").append_uint(own_slot()).append_text("|").append_u64(tick);
        row.append_text("|").append_uint(clients()).append_text("|").append_uint(window_k());
        row.append_text("|").append_chars(blob);
        row.length()
    };
    if n <= 0
        || n as usize + 2 + SIGNATURE_HEX_MAX as usize >= DATAGRAM_BYTES
        || !crypto_sign(&text[..n as usize], &mut signature)
    {
        return 0;
    }
    let s = signature.iter().position(|&b| b == 0).unwrap_or(signature.len());
    if s > SIGNATURE_HEX_MAX as usize {
        return 0;
    }
    let n = n as usize;
    text[n] = b'|';
    text[n + 1..n + 1 + s].copy_from_slice(&signature[..s]);
    crypto_seal(&text[..n + 1 + s])
}

/// Own proposal `blob` sealed with `tick`, after its report left (C's peer_sealed): held for T = tick + 1 + k, sent
/// once to every routed peer; the first call opens the peer socket (FAILED: relay only). 0 or a stop reason.
pub fn send_sealed(tick: u64, blob: &[u8]) -> u32 {
    if !is_on() {
        return 0;
    }
    if STATE.links.get() == LINKS_HELLO && socket() == INVALID_SOCKET && !open_socket() {
        STATE.links.set(LINKS_FAILED);
    }
    let at =
        find_entry(tick.wrapping_add(1).wrapping_add(u64::from(window_k())), true).expect("a created entry");
    let own = (own_slot() - 1) as usize;
    STATE.entries.with_mut(|entries| {
        let e = &mut entries[at];
        e.blobs[own][..blob.len()].copy_from_slice(blob);
        e.blobs[own][blob.len()] = 0;
        e.have |= 1u32 << own;
    });
    mark_complete(at);
    if STATE.links.get() == LINKS_ACTIVE {
        if STATE.pending.get() != 0 {
            resolve_routes();
        }
        let sealed = if crypto_armed() { seal_wire_record(tick, blob) } else { seal_text_record(tick, blob) };
        let routes = STATE.routes.get();
        for i in 0..clients() {
            if sealed == 0 {
                break;
            }
            if STATE.routed.get() & (1u32 << i) != 0 {
                send_to_peer(&routes[i as usize], scratch_bytes(), sealed);
                STATE.sent.bump();
            }
        }
    }
    poll(tick_count_ms())
}
