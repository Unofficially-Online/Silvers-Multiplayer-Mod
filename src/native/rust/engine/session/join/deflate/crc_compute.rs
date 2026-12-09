//! CRC-32 for the gzip trailer, eight bytes a step.
use core::sync::atomic::Ordering::SeqCst;

use super::state::STATE;

/// The reflected CRC-32 polynomial.
const POLYNOMIAL: u32 = 0xedb8_8320;

/// The eight tables, built once (C's gzd_crc_init).
pub fn compute_table() {
    if STATE.crc_ready.load(SeqCst) != 0 {
        return;
    }
    let table = &STATE.crc_table;
    for i in 0..256u32 {
        let mut c = i;
        for _ in 0..8 {
            c = if c & 1 != 0 { (c >> 1) ^ POLYNOMIAL } else { c >> 1 };
        }
        table.set_at2(0, i as usize, c);
    }
    for i in 0..256 {
        for t in 1..8 {
            let previous = table.at2(t - 1, i);
            table.set_at2(t, i, (previous >> 8) ^ table.at2(0, (previous & 0xff) as usize));
        }
    }
    STATE.crc_ready.store(1, SeqCst);
}

/// `crc` continued over `bytes` (C's gzd_crc).
pub fn compute_crc(crc: u32, bytes: &[u8]) -> u32 {
    let table = &STATE.crc_table;
    let at = |t: usize, index: u32| table.at2(t, index as usize);
    let mut crc = !crc;
    let mut words = bytes.chunks_exact(8);
    for word in &mut words {
        let a = u32::from_le_bytes([word[0], word[1], word[2], word[3]]) ^ crc;
        let b = u32::from_le_bytes([word[4], word[5], word[6], word[7]]);
        crc = at(7, a & 0xff)
            ^ at(6, (a >> 8) & 0xff)
            ^ at(5, (a >> 16) & 0xff)
            ^ at(4, a >> 24)
            ^ at(3, b & 0xff)
            ^ at(2, (b >> 8) & 0xff)
            ^ at(1, (b >> 16) & 0xff)
            ^ at(0, b >> 24);
    }
    for &byte in words.remainder() {
        crc = (crc >> 8) ^ at(0, (crc ^ u32::from(byte)) & 0xff);
    }
    !crc
}
