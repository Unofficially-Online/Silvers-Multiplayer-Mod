//! Peer link datagrams sealed: slot clients lookahead 0 | tick (LE) | length (LE16) | blob | the record's
//! signature, sealed on channel PEER for every peer.
use super::bytes_encode::{write_le16, write_le64};
use super::datagrams_encode::encode_seal;
use super::records_encode::encode_record_signature;
use super::types::{BLOB_MAX, CHANNEL_PEER, PEER_HEAD, SID_BYTES, SIG_BYTES, Tx};

/// Signs and seals one input record of the stream's sender into `out` (C's wc_peer_seal; None = NULL): the sealed
/// size, or 0 refused.
#[allow(clippy::too_many_arguments)]
pub fn encode_peer_datagram(
    t: Option<&mut Tx>,
    sid: Option<&[u8; SID_BYTES]>,
    secret: Option<&[u8; 64]>,
    clients: u32,
    lookahead: u32,
    tick: u64,
    blob: Option<&[u8]>,
    n: usize,
    out: Option<&mut [u8]>,
) -> usize {
    let mut p = [0u8; PEER_HEAD + BLOB_MAX + SIG_BYTES];
    let Some(t) = t.filter(|t| u32::from(t.k.channel) == CHANNEL_PEER) else {
        return 0;
    };
    // C forms the signature's place before the record refuses n > BLOB_MAX; nothing is written then.
    let mut sig = [0u8; SIG_BYTES];
    let signed = n <= BLOB_MAX
        && encode_record_signature(
            Some(&mut sig),
            secret,
            sid,
            u32::from(t.k.sender),
            clients,
            lookahead,
            tick,
            blob,
            n,
        );
    if !signed {
        return 0;
    }
    p[PEER_HEAD + n..PEER_HEAD + n + SIG_BYTES].copy_from_slice(&sig);
    p[0] = t.k.sender;
    p[1] = clients as u8;
    p[2] = lookahead as u8;
    p[3] = 0;
    write_le64(&mut p[4..], tick);
    write_le16(&mut p[12..], n);
    if n != 0 {
        p[PEER_HEAD..PEER_HEAD + n].copy_from_slice(&blob.unwrap_or(&[])[..n]);
    }
    encode_seal(Some(t), sid, Some(&p[..]), PEER_HEAD + n + SIG_BYTES, out)
}
