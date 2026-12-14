//! Validate before touching the output, then leave the decoded prefix in place on a late refusal.
use super::types::{KNOWN, Packet, Record, UNMAPPED, VERSION};

/// The four header checks precede even the clear of the destination record.
pub fn valid_header(packet: &Packet) -> bool {
    packet[0] == VERSION && packet[1] & !KNOWN == 0 && packet[18] & 0xf0 == 0 && packet[19] == 0
}

/// Decode a header-checked record. The invalid Q15 sentinel itself is written before refusal.
pub fn decode_body(packet: &Packet, record: &mut Record) -> bool {
    *record = Record {
        mode: packet[1],
        buttons: packet[18],
        capture16: u16::from_le_bytes([packet[2], packet[3]]),
        ..Record::default()
    };
    for (q, pair) in record.q.iter_mut().zip(packet[4..18].chunks_exact(2)) {
        *q = i16::from_le_bytes([pair[0], pair[1]]);
        if *q == i16::MIN {
            return false;
        }
    }
    record.target = u64::from_le_bytes(packet[20..].try_into().expect("pilot target bytes"));
    record.target == 0 || record.mode & UNMAPPED == 0
}

/// Only the lowercase wire alphabet is valid.
pub fn digit(byte: u8) -> Option<u8> {
    match byte {
        b'0'..=b'9' => Some(byte - b'0'),
        b'a'..=b'f' => Some(byte - b'a' + 10),
        _ => None,
    }
}

/// Preserve the high nibble if the low nibble is the first invalid character.
pub fn unhex(text: &[u8], out: &mut [u8]) -> Option<()> {
    for (i, pair) in text.chunks_exact(2).enumerate() {
        out[i] = digit(pair[0])? << 4;
        out[i] |= digit(pair[1])?;
    }
    Some(())
}

/// Internal callers only consume complete records.
pub fn record(packet: &Packet) -> Option<Record> {
    let mut record = Record::default();
    (valid_header(packet) && decode_body(packet, &mut record)).then_some(record)
}
